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
	mem::Heirarchy hr(t);
	hr.run();
	
	return 0;
}
