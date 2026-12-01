#include "stm32f10x.h"
#include "app.h"
#include "scheduler.h"

int main(void)
{
    App_Init();

    while (1) {
        Scheduler_Run();
    }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
    (void)file;
    (void)line;
    while (1) {
    }
}
#endif
