#ifdef PSP_PLATFORM

#include "psp/system/PspBootstrap.h"

int main()
{
    PspBootstrap::init();
    PspBootstrap::runBootTest();
    PspBootstrap::shutdown();
    return 0;
}

#endif // PSP_PLATFORM
