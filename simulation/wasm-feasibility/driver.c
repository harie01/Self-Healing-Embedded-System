#include <stdio.h>
#include <stdint.h>
int32_t api_init(uint32_t); int32_t api_tick(void); int32_t api_inject_stuck(uint32_t,uint32_t,uint64_t,uint64_t);
int32_t api_sys_state(void); int32_t api_task_mode(uint32_t); int32_t api_task_active(uint32_t); int32_t api_telemetry_alive(void);
int main(void) {
    printf("init rc=%d\n", api_init(2));
    for (int k = 1; k <= 10; ++k) {
        int blk = api_task_active(0);
        int rc_inj = api_inject_stuck((uint32_t)blk, 0U, 0xFFFFULL, 0ULL);
        int rc = api_tick();
        printf("fault %2d block %2d inj=%d tick=%d sys=%d task0_mode=%d task0_active=%d alive=%d\n", k, blk, rc_inj, rc, api_sys_state(), api_task_mode(0), api_task_active(0), api_telemetry_alive());
    }
    return 0;
}
