#pragma once

#include<random>
#include<vector>
#include"Timer.h"
#include<sys/mman.h>
#include<cerrno>
#include<cstring>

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
}