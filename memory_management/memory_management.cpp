// memory_management.cpp : Defines the entry point for the application.
//

#include "memory_management.h"
#include "internal/Timer.h"
#include "internal/mem_access_hierarchy.h"

using namespace std;

int main()
{
	std::cout << "Hello boss" << std::endl;

	Timer t;
	//mem::Heirarchy hr(t);
	//hr.run();

	//mem::mmp mmp;
	//int x = mmp.alloc();
	//std::cout << "x: " << x << std::endl;

	//mem::TLB_REACH_ADV tlb(t);
	//tlb.Run();
	
	mem::MeasurePageFaultAndCOW cw(&t);
	cw.run();
	
	return 0;
}
