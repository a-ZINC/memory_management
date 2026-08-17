#pragma once

#include<random>
#include<vector>
#include"Timer.h"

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
}