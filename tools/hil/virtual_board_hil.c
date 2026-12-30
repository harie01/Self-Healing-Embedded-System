#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "w25q16rv.h"
#include "mb85rs64v.h"
#include "aegismem_phys_hal.h"
#include "aegismem_engine.h"
#include "board_pins.h"
#define T(c,n) do{if(c){pass++;printf("[PASS] %s\n",n);}else{fail++;printf("[FAIL] %s\n",n);}}while(0)
typedef struct {
    uint8_t nor[W25Q16_TOTAL_BYTES], fram[MB85RS64V_TOTAL_BYTES];
    uint32_t tick, addr; size_t pos; uint8_t cmd;
    bool ncs, fcs, nwel, fwel, stuck, fail_nor_once, fail_fram_once;
    bool nor_reset_enable; uint32_t nor_reset_count; uint8_t nor_sr1, fram_sr;
    unsigned busy; int cut; unsigned cuts; uint64_t spi, pp, erase, fw;
} vb_t;
static vb_t b;static unsigned pass,fail;
static bool eqwords(const aegis_ecc_word_t*a,const aegis_ecc_word_t*z){for(size_t i=0;i<AEGIS_BLOCK_WORDS;i++){if(a[i].data!=z[i].data||a[i].ecc!=z[i].ecc)return false;}return true;}
static void parser(void){b.pos=0;b.cmd=0;b.addr=0;}
static uint32_t tick(void*x){return ++((vb_t*)x)->tick;}
static void delay(void*x,uint32_t n){((vb_t*)x)->tick+=n;}
static void gpio(void *x, uint8_t p, uint8_t pin, bool level) {
    (void)x;
    if (p == BOARD_PIN_NOR_CS_PORT && pin == BOARD_PIN_NOR_CS_BIT) {
        if (b.ncs && level) {
            if (b.cmd == W25Q16_CMD_PAGE_PROGRAM || b.cmd == W25Q16_CMD_SECTOR_ERASE) b.nwel = false;
            parser();
        }
        b.ncs = !level;
    }
    if (p == BOARD_PIN_FRAM_CS_PORT && pin == BOARD_PIN_FRAM_CS_BIT) {
        if (b.fcs && level) parser();
        b.fcs = !level;
    }
}
static bool gr(void*x,uint8_t p,uint8_t n){(void)x;(void)p;(void)n;return false;}
static hw_status_t nor(const uint8_t *tx, uint8_t *rx, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        uint8_t o = tx ? tx[i] : 0xFFU, in = 0xFFU;
        if (b.pos == 0U) {
            b.cmd = o; b.addr = 0U;
            if (o == W25Q16_CMD_WRITE_ENABLE) b.nwel = true;
            if (o == W25Q16_CMD_WRITE_DISABLE) b.nwel = false;
            if (o == W25Q16_CMD_ENABLE_RESET) b.nor_reset_enable = true;
            if (o == W25Q16_CMD_RESET_DEVICE) {
                if (b.nor_reset_enable && !b.stuck && b.busy == 0U) {
                    b.nwel = false; b.nor_reset_count++;
                }
                b.nor_reset_enable = false;
            }
        } else if (b.cmd == W25Q16_CMD_JEDEC_ID) {
            if (b.pos == 1U) in = 0xEFU;
            else if (b.pos == 2U) in = 0x70U;
            else if (b.pos == 3U) in = 0x15U;
        } else if (b.cmd == W25Q16_CMD_READ_SR1) {
            in = (uint8_t)(b.nor_sr1 | (b.nwel ? W25Q16_SR1_WEL_MASK : 0U));
            if (b.stuck || b.busy != 0U) {
                in |= W25Q16_SR1_BUSY_MASK;
                if (!b.stuck && b.busy != 0U) b.busy--;
            }
        } else if (b.cmd == W25Q16_CMD_READ_DATA || b.cmd == W25Q16_CMD_PAGE_PROGRAM ||
                   b.cmd == W25Q16_CMD_SECTOR_ERASE) {
            if (b.pos <= 3U) {
                b.addr = (b.addr << 8U) | o;
                if (b.pos == 3U && b.cmd == W25Q16_CMD_SECTOR_ERASE) {
                    if (!b.nwel || (b.addr % W25Q16_SECTOR_SIZE) != 0U || b.addr >= W25Q16_TOTAL_BYTES) return HW_ERR_BUS;
                    memset(b.nor + b.addr, 0xFF, W25Q16_SECTOR_SIZE); b.erase++; b.busy = 2U;
                }
            } else if (b.cmd == W25Q16_CMD_READ_DATA) {
                if (b.addr >= W25Q16_TOTAL_BYTES) return HW_ERR_BUS;
                in = b.nor[b.addr++];
            } else if (b.cmd == W25Q16_CMD_PAGE_PROGRAM) {
                if (!b.nwel || b.addr >= W25Q16_TOTAL_BYTES) return HW_ERR_BUS;
                if (b.cut == 0) { b.cuts++; return HW_ERR_BUS; }
                b.nor[b.addr++] &= o; b.pp++;
                if (b.cut > 0) b.cut--;
                b.busy = 1U;
            }
        }
        if (rx) rx[i] = in;
        b.pos++;
    }
    return HW_OK;
}
static hw_status_t fram(const uint8_t *tx, uint8_t *rx, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        uint8_t o = tx ? tx[i] : 0xFFU, in = 0xFFU;
        if (b.pos == 0U) {
            b.cmd = o; b.addr = 0U;
            if (o == MB85RS64V_CMD_WREN) b.fwel = true;
            if (o == MB85RS64V_CMD_WRDI) b.fwel = false;
        } else if (b.cmd == MB85RS64V_CMD_RDSR) {
            if (b.pos == 1U) in = (uint8_t)(b.fram_sr | (b.fwel ? MB85RS64V_SR_WEL_MASK : 0U));
        } else if (b.cmd == MB85RS64V_CMD_RDID) {
            const uint8_t id[4] = {0x04U, 0x7FU, 0x23U, 0x03U};
            if (b.pos >= 1U && b.pos <= 4U) in = id[b.pos - 1U];
        } else if (b.cmd == MB85RS64V_CMD_READ || b.cmd == MB85RS64V_CMD_WRITE) {
            if (b.pos <= 2U) b.addr = (b.addr << 8U) | o;
            else {
                if (b.addr >= MB85RS64V_TOTAL_BYTES) return HW_ERR_BUS;
                if (b.cmd == MB85RS64V_CMD_READ) in = b.fram[b.addr++];
                else if (b.fwel) { b.fram[b.addr++] = o; b.fw++; }
                else return HW_ERR_BUS;
            }
        }
        if (rx) rx[i] = in;
        b.pos++;
    }
    return HW_OK;
}
static hw_status_t spi(void*x,const uint8_t*t,uint8_t*r,size_t n){(void)x;b.spi++;if(b.ncs){if(b.fail_nor_once){b.fail_nor_once=false;return HW_ERR_BUS;}return nor(t,r,n);}if(b.fcs){if(b.fail_fram_once){b.fail_fram_once=false;return HW_ERR_BUS;}return fram(t,r,n);}return HW_ERR_BUS;}
int main(void){memset(&b,0,sizeof(b));memset(b.nor,255,sizeof(b.nor));memset(b.fram,255,sizeof(b.fram));b.cut=-1;b.busy=3U;aegis_hw_ops_t ops={0};ops.ctx=&b;ops.get_tick_ms=tick;ops.delay_ms=delay;ops.gpio_write=gpio;ops.gpio_read=gr;ops.spi_transfer=spi;w25q16_t n;mb85rs64v_t f;aegis_phys_hal_t h;
T(w25q16_init(&n,&ops,BOARD_PIN_NOR_CS_PORT,BOARD_PIN_NOR_CS_BIT)==HW_OK,"NOR driver init");T(b.busy==0U,"NOR init waits for an operation that survived MCU reset");T(b.nor_reset_count==1U,"NOR init sends 66h/99h reset sequence");T(mb85rs64v_init(&f,&ops,BOARD_PIN_FRAM_CS_PORT,BOARD_PIN_FRAM_CS_BIT)==HW_OK,"FRAM driver init");uint8_t fs=0;T(mb85rs64v_read_status(&f,&fs)==HW_OK&&fs==0,"FRAM status/protection clear");aegis_phys_hal_init(&h,&n,&f);
uint8_t ni[3]={0},fi[4]={0};T(w25q16_read_jedec_id(&n,ni)==HW_OK&&ni[0]==239&&ni[1]==112&&ni[2]==21,"NOR JEDEC ID EF7015");T(mb85rs64v_read_id(&f,fi)==HW_OK&&fi[0]==4&&fi[1]==127&&fi[2]==35&&fi[3]==3,"FRAM RDID active MB85RS64T");T(mb85rs64v_is_supported_id(fi),"FRAM active ID accepted");b.fail_nor_once=true;T(w25q16_read_jedec_id(&n,ni)==HW_ERR_BUS,"Injected NOR SPI transport failure propagated");T(w25q16_read_jedec_id(&n,ni)==HW_OK&&ni[0]==239,"NOR driver recovers after transient SPI failure");b.fail_fram_once=true;T(mb85rs64v_read_id(&f,fi)==HW_ERR_BUS,"Injected FRAM SPI transport failure propagated");T(mb85rs64v_read_id(&f,fi)==HW_OK&&mb85rs64v_is_supported_id(fi),"FRAM driver recovers after transient SPI failure");
uint8_t d[32],q[32];for(size_t i=0;i<32;i++)d[i]=(uint8_t)(0xF0^i);T(w25q16_page_program(&n,0x120,d,32)==HW_OK,"NOR page program via driver");T(w25q16_read(&n,0x120,q,32)==HW_OK&&!memcmp(d,q,32),"NOR readback");T(w25q16_page_program(&n,0x1F0,d,32)==HW_ERR_INVALID,"NOR page-crossing rejected");T(w25q16_sector_erase(&n,0)==HW_OK,"NOR sector erase");T(w25q16_read(&n,0x120,q,32)==HW_OK&&q[0]==255,"NOR erased data reads FF");T(w25q16_sector_erase(&n,1)==HW_ERR_INVALID,"unaligned NOR erase rejected");
uint8_t fd[64],fq[64];for(size_t i=0;i<64;i++)fd[i]=(uint8_t)(i*3);T(mb85rs64v_write(&f,0x1F00,fd,64)==HW_OK,"FRAM write command");T(mb85rs64v_read(&f,0x1F00,fq,64)==HW_OK&&!memcmp(fd,fq,64),"FRAM readback/persistence");T(mb85rs64v_read(&f,8190,fq,8)==HW_ERR_INVALID,"FRAM boundary rejected");
aegis_ecc_word_t a[AEGIS_BLOCK_WORDS],z[AEGIS_BLOCK_WORDS];uint32_t crc=0x89abcdef,got=0;for(size_t i=0;i<AEGIS_BLOCK_WORDS;i++){a[i].data=0x1020304050607080ULL+i;a[i].ecc=(uint8_t)(i^90);}T(aegis_phys_hal_write_block(&h,1,a,crc)==AEGIS_OK,"Physical HAL commits block through NOR driver");T(aegis_phys_hal_read_block(&h,1,z,&got)==AEGIS_OK&&got==crc&&eqwords(a,z),"Physical HAL record roundtrip");T(aegis_phys_hal_erase_block(&h,0)==AEGIS_ERR_INVALID_ARG,"Golden Core erase protection");T(aegis_phys_hal_write_block(&h,0,a,crc)==AEGIS_ERR_INVALID_ARG,"Golden Core write protection");
uint8_t j[AEGIS_JOURNAL_WIRE_BYTES],jr[AEGIS_JOURNAL_WIRE_BYTES];for(size_t i=0;i<sizeof(j);i++)j[i]=(uint8_t)(i^165);T(aegis_phys_hal_journal_write(&h,2,j,sizeof(j))==AEGIS_OK,"FRAM journal write and verify via physical HAL");T(aegis_phys_hal_journal_read(&h,2,jr,sizeof(jr))==AEGIS_OK&&!memcmp(j,jr,sizeof(j)),"FRAM journal readback");

/* Exercise the actual engine above the physical NOR/FRAM HAL, not only the drivers. */
aegis_storage_t storage; aegis_engine_t provisioned, cold; aegis_telemetry_pkt_t pkt;
uint8_t app_before[AEGIS_RECORD_BYTES], app_after[AEGIS_RECORD_BYTES];
T(aegis_phys_hal_factory_reset_journal(&h)==AEGIS_OK,"Engine HIL: wipe all journal replicas before factory provisioning");
aegis_phys_hal_bind_storage(&h,&storage);
T(storage.ops->get_erase_count(storage.ctx,9U)==0U,"Wear metadata starts at zero on blank FRAM");
T(aegis_phys_hal_erase_block(&h,9U)==AEGIS_OK,"Wear metadata is committed before a NOR erase");
T(storage.ops->get_erase_count(storage.ctx,9U)==1U,"Wear count increments after a verified FRAM metadata commit");
aegis_phys_hal_init(&h,&n,&f);
aegis_phys_hal_bind_storage(&h,&storage);
T(storage.ops->get_erase_count(storage.ctx,9U)==1U,"Wear count survives physical HAL reinitialization");
aegis_err_t prep_rc=aegis_phys_hal_factory_prepare_spares(&h);
if(prep_rc!=AEGIS_OK) printf("Factory spare preparation error: %d\\n",(int)prep_rc);
T(prep_rc==AEGIS_OK,"Factory preparation erases and verifies all spare sectors");
h.golden_write_unlocked=true;
/* Bind the physical adapter; do not use a simulation backend. */
aegis_phys_hal_bind_storage(&h,&storage);
aegis_err_t engine_rc=aegis_engine_factory_init_storage(&provisioned,AEGIS_MODE_AEGISMEM,&storage);
h.golden_write_unlocked=false;
T(engine_rc==AEGIS_OK,"Engine HIL: factory provisioning commits over virtual SPI NOR/FRAM");
aegis_ecc_word_t spare_words[AEGIS_BLOCK_WORDS]; uint32_t spare_crc=0U;
bool spare_blank = aegis_phys_hal_read_block(&h,9U,spare_words,&spare_crc)==AEGIS_OK &&
                   spare_crc==UINT32_MAX;
if (spare_blank) {
    for (uint8_t wi=0U; wi<AEGIS_BLOCK_WORDS; ++wi) {
        if (spare_words[wi].data!=UINT64_MAX || spare_words[wi].ecc!=0xFFU) spare_blank=false;
    }
}
T(spare_blank,"Factory provisioning erases and verifies every spare block");
T(storage.ops->get_erase_count(storage.ctx,9U)==2U,"Factory provisioning preserves and increments the prior spare wear count");
T(aegis_phys_hal_factory_reset_journal(&h)==AEGIS_OK,"Re-provision imports the last valid journal wear counters before clearing slots");
uint32_t repro_wear_before=storage.ops->get_erase_count(storage.ctx,9U);
T(repro_wear_before==2U,"Re-provision preserves the existing spare wear count");
aegis_err_t repro_spare_rc=aegis_phys_hal_factory_prepare_spares(&h);
T(repro_spare_rc==AEGIS_OK,"Re-provision erases and verifies spare sectors again");
h.golden_write_unlocked=true;
engine_rc=aegis_engine_factory_init_storage(&provisioned,AEGIS_MODE_AEGISMEM,&storage);
h.golden_write_unlocked=false;
T(engine_rc==AEGIS_OK,"Re-provision recreates the durable map after preserving wear");
uint32_t repro_wear_after=storage.ops->get_erase_count(storage.ctx,9U);
T(repro_wear_after==3U,"Re-provision increments the persisted wear count exactly once per erase");
engine_rc=aegis_engine_cold_boot_storage(&cold,AEGIS_MODE_AEGISMEM,&storage,aegis_engine_default_golden_crc());
T(engine_rc==AEGIS_OK,"Engine HIL: cold boot loads the physical journal and validates Golden");
uint8_t active_before=cold.map.tasks[0].active_block;
T(aegis_engine_read_record(&cold,0U,app_before)==AEGIS_OK,"Engine HIL: application record reads through physical HAL");
/* Flip two data bits in the physical NOR model; leave the ECC byte untouched. */
b.nor[(size_t)active_before*PHYS_NOR_SECTOR_STRIDE*W25Q16_SECTOR_SIZE]^=0x03U;
engine_rc=AEGIS_ERR_RECOVERY_PENDING;
for(unsigned i=0U;i<16U&&engine_rc==AEGIS_ERR_RECOVERY_PENDING;i++) engine_rc=aegis_engine_tick(&cold,&pkt);
T(engine_rc==AEGIS_OK,"Engine HIL: active-block corruption completes bounded spare relocation");
T(cold.map.tasks[0].active_block!=active_before&&cold.map.tasks[0].mode==TASK_RELOCATED,
  "Engine HIL: journal publishes the verified replacement block");
T(aegis_engine_read_record(&cold,0U,app_after)==AEGIS_OK&&!memcmp(app_before,app_after,sizeof(app_before)),
  "Engine HIL: application data survives physical-media recovery byte-for-byte");
T(aegis_is_telemetry_alive(&cold),"Engine HIL: telemetry remains alive after relocation");

memset(d,51,sizeof(d));b.cut=7;T(w25q16_page_program(&n,0x800,d,24)==HW_ERR_BUS,"Injected mid-program power loss surfaced");b.cut=-1;T(b.cuts==1,"Power-loss event counted");T(w25q16_read(&n,0x800,q,24)==HW_OK&&q[0]==51&&q[6]==51&&q[7]==255,"Partial NOR write boundary persists");b.stuck=true;T(w25q16_wait_ready(&n,5)==HW_ERR_TIMEOUT,"NOR BUSY timeout fail-safe");b.stuck=false;
printf("SPI transactions=%llu; NOR programmed=%llu bytes; erase=%llu; FRAM written=%llu bytes; power-cuts=%u\n",(unsigned long long)b.spi,(unsigned long long)b.pp,(unsigned long long)b.erase,(unsigned long long)b.fw,b.cuts);printf("VIRTUAL-HIL: %u passed, %u failed. Host-executed model, not physical HIL.\n",pass,fail);return fail?1:0;}


