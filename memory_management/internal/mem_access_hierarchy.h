#pragma once

#include<random>
#include<vector>
#include"Timer.h"
#include<sys/mman.h>
#include<cerrno>
#include<cstring>
#include <sys/resource.h>
#include <sys/unistd.h>
#include <sys/wait.h>

#ifndef MAP_HUGE_SHIFT
#define MAP_HUGE_SHIFT 26
#endif
#ifndef MAP_HUGE_2MB
#define MAP_HUGE_2MB (21 << MAP_HUGE_SHIFT)   // kernel ABI: log2(page size) << 26
#endif


namespace mem {
	struct Node {
		Node* next;
	};
	class Heirarchy {
	private:
		Node* build_ring(int count, std::mt19937_64& rng) {
			Node* buffer = new Node[count];
			std::vector<int> order(count);
			for (int i = 0; i < count; i++) order[i] = i;
			std::shuffle(order.begin(), order.end(), rng);

			for (int i = 0; i < count; i++) {
				buffer[order[i]].next = &buffer[order[(i + 1) % count]];
			}
			return &buffer[0];
		}

	public:
		Heirarchy(Timer& t) : t(t), size_kbs({ 4, 8, 16, 32, 48, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 65536, 131072 }) {};
		void run() {
			std::mt19937_64 rng;
			for (auto& kb : size_kbs) {
				size_t count = (kb * 1024) / sizeof(Node);
				Node* begin = build_ring(count, rng);
				uint64_t hops = itr / (count > 1'000'000 ? 4 : 1);
				// make it hot bro
				for (int i = 0; i < count; i++) begin = begin->next;

				t.start();
				for (int i = 0; i < hops; i++) begin = begin->next;
				double timeTaken = t.stop("cache miss/hit", false);

				volatile void* sink = begin;
				(void)sink;

				double timeTakenPerHops = double(timeTaken * 1e9) / hops;

				std::cout << "kbs: " << kb << ", Time taken: " << timeTaken << ", Time taken per hops: " << timeTakenPerHops << "ns/hops" << std::endl;
			}
		};
	private:
		Timer t;
		std::vector<size_t> size_kbs;
		uint64_t itr = 200'000'000;
	};

	class mmp {
	public:
		int alloc() {
			void* p = mmap(
			nullptr,
			page_size,
			PROT_READ | PROT_WRITE,
			MAP_PRIVATE | MAP_ANONYMOUS,
			-1, 
			0);

			if (p == MAP_FAILED) {
				std::cerr << "[ERROR]: " << std::strerror(errno) << std::endl;
				return -1;
			}

			int* a = reinterpret_cast<int*>(p);
			std::cout << "a: " << a[0] << std::endl;//page fault
			a[0] = 42;
			std::cout << "a: " << a[0] <<", " <<  a[1] << std::endl;//page fault due to a[1] no file backed so we create page with 0

			if (munmap(p, page_size) == -1) {
				std::cerr << "[ERROR]: " << std::strerror(errno) << std::endl;
				return -2;
			}

			return 0;
		}
	private :
		int page_size = 4'096;
	};

	class TLB_REACH_ADV {
	public:
		TLB_REACH_ADV(Timer t) : t_(t) {}

		Node* build_chain(void* mem, std::mt19937_64 rng) {
			size_t entry = listSize_ / sizeof(Node);
			Node* head = reinterpret_cast<Node*>(mem);
			std::vector<uint64_t> order(entry);
			for (int i = 0; i < entry; i++) {
				order[i] = i;
			}
			std::shuffle(order.begin(), order.end(), rng);
			for (size_t i = 0; i < entry; i++) {
				head[order[i]].next = &head[order[(i + 1) % entry]];
			}
			return &head[0];
		}

		uint64_t runLoops(Node* head, std::string str) {
			Node* temp = head;
			t_.start();
			for (int i = 0; i < itr_; i++) {
				temp = temp->next;
			}
			double end = t_.stop("x", false);
			volatile void* p = temp;
			(void)temp;
			std::cout << "[BENCHMARK]: " << '"' << str << " | " <<  (end * 1e9) / itr_ << "ns / hops" << std::endl;

			return reinterpret_cast<uintptr_t>(temp);
		}

		void Run() {
			std::mt19937_64 rng(4362);
			// 4Kb page
			void* mem4kb = mmap(NULL, listSize_, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
			if(mem4kb == MAP_FAILED) {
				std::cerr << "[ERROR]: " << strerror(errno) << "| 4kb" << std::endl;
				return;
			}
			Node* head4kb = build_chain(mem4kb, rng);
			uint64_t final_val = runLoops(head4kb, "4kb");
			munmap(mem4kb, listSize_);
			std::cout << "checksum: " << final_val << std::endl;

			void* mem2mb = mmap(NULL, listSize_, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_HUGE_2MB, -1, 0);
			if (mem2mb == MAP_FAILED) {
				std::cerr << "[ERROR]: " << strerror(errno) << "| 2mb" << std::endl;
				return;
			}
			Node* head2mb = build_chain(mem2mb, rng);
			uint64_t final_val_2mb = runLoops(head2mb, "2mb");
			munmap(mem2mb, listSize_);
			std::cout << "checksum: " << final_val_2mb << std::endl;
			
		}

	private:
		uint64_t itr_ = 500'000'000;
		Timer t_;
		size_t listSize_ = 256ULL * 1024 * 1024;
	};

	class MeasurePageFaultAndCOW {
	private:
		long getPageFault() {
			struct rusage ru;
			getrusage(RUSAGE_SELF, &ru);
			return ru.ru_minflt;
		}

		void page_fault_ex() {
			void* mem = mmap(NULL, total_, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
			if (mem == MAP_FAILED) {
				std::cerr << "[ERROR]: " << strerror(errno) << std::endl;
				return;
			}

			uint8_t* arr = reinterpret_cast<uint8_t*>(mem);
			for (int i = 0; i < page_; i++) {
				long before = getPageFault();
				t->start();
				arr[i * page_size_] = i;
				double after_t = t->stop("ex", false) * 1e9;
				long after = getPageFault();
				std::cout << "[" << i << "]: before -> " << before << ", after -> " << after << ", value: " << arr[i * page_size_] << ", time: " << after_t << "ns" << std::endl;
			}

			long before = getPageFault();
			t->start();
			arr[0] = 42;
			double after_s = t->stop("ex", false) * 1e9;
			long after = getPageFault();
			std::cout << "[" << "no fault" << "]: before -> " << before << ", after -> " << after << ", value: " << arr[0] << ", time: " << after_s << "ns" << std::endl;
			munmap(mem, total_);
		}

		void page_fault_read_ex() {
			void* mem = mmap(NULL, total_, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
			if (mem == MAP_FAILED) {
				std::cerr << "[ERROR]: " << strerror(errno) << std::endl;
				return;
			}

			uint8_t* arr = reinterpret_cast<uint8_t*>(mem);
			for (int i = 0; i < page_; i++) {
				long before = getPageFault();
				t->start();
				volatile uint8_t dump = arr[i * page_size_];
				(void)dump;
				double after_t = t->stop("ex", false) * 1e9;
				long after = getPageFault();
				std::cout << "[" << i << "]: before -> " << before << ", after -> " << after << ", value: " << arr[i * page_size_] << ", time: " << after_t << "ns" << std::endl;
			}

			long before = getPageFault();
			t->start();
			arr[0] = 42;
			double after_s = t->stop("ex", false) * 1e9;
			long after = getPageFault();
			std::cout << "[" << "no fault" << "]: before -> " << before << ", after -> " << after << ", value: " << arr[0] << ", time: " << after_s << "ns" << std::endl;
			munmap(mem, total_);
		}


		void cow_ex() {
			void* mem = mmap(NULL, total_, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
			if (mem == MAP_FAILED) {
				std::cerr << "[ERROR]: " << strerror(errno) << std::endl;
				return;
			}

			uint8_t* arr = reinterpret_cast<uint8_t*>(mem);

			for (int i = 0; i < page_;i++) {
				arr[i * page_size_] = i;
			}

			pid_t l = fork();
			if (l < 0) {
				std::cerr << "[ERROR|FORK]: " << strerror(errno) << std::endl;
				return;
			}
			
			if (l == 0) {
				for (int i = 0; i < page_; i++) {
					long before_read = getPageFault();
					t->start();
					volatile int dump = arr[i * page_size_];
					(void)dump;
					double after_t = t->stop("e", false) * 1e9;
					long after_read = getPageFault();
					
					t->start();
					arr[i * page_size_] = i * 2;
					double after_w = t->stop("ex", false) * 1e9;
					double after_write = getPageFault();

					std::cout << "[" << i << "]: before -> " << before_read << ", after read -> " << after_read << ", after write -> " << after_write << ", value: " << arr[i * page_size_] << ", read time: " << after_t << "ns, write time: " << after_w << "ns" << std::endl;
				}
				_exit(0);
			}
			else {
				int status;
				waitpid(l, &status, 0);
				bool corrupted = false;
				for (int i = 0; i < page_;i++) {
					if (arr[i * page_size_] != i) {
						corrupted = true;
						std::cout << "CHNAGED: " << i << ", val: " << arr[i * page_size_] << std::endl;
					}
				}

				if (!corrupted) {
					std::cout << "[parent] All " <<page_ << "pages UNCHANGED.COW isolation confirmed.\n";
				}
			}
			munmap(mem, total_);
		}
	public:
		void run() {
			std::cout << "------- PAGE FAULT WRITE EXAMPLE ---------" << std::endl;
			page_fault_ex();
			std::cout << "------- PAGE FAULT READ EXAMPLE ---------" << std::endl;
			page_fault_ex();
			std::cout << "------- COW ISOLATION EXAMPLE ---------" << std::endl;
			cow_ex();
		}

	public:
		MeasurePageFaultAndCOW(Timer* t) : t(t) {};

	private:
		int page_ = 10;
		int page_size_ = 4096;
		int total_ = page_ * page_size_;
		Timer* t;
	};
}