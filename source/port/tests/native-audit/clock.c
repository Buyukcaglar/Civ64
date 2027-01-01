#include <stdio.h>
#include <stdint.h>
#include "present.h"
#include "pamiga_clock.h"
#include "patari.h"
static uint64_t host_time=9000000,vm_time=1000;
static int checks,failures;
uint64_t host_now_us(void){return host_time;}
uint64_t w16q_now_us(void){return vm_time;}
#define CHECK(c,s) do{checks++;if(!(c)){failures++;printf("FAIL %s\n",s);}}while(0)
int main(void)
{
    int policy;
    for(policy=PRESENT_TICK_VIRTUAL;policy<=PRESENT_TICK_EVERY;policy++) {
        uint64_t expected;present_set_tick_clock(policy,20000);expected=policy==PRESENT_TICK_HOST?host_time:vm_time;
        CHECK(pamiga_animation_time(vm_time)==expected,"Amiga origin uses selected clock");
        CHECK(patari_animation_time(vm_time)==expected,"Atari origin uses selected clock");
        CHECK(pamiga_now_us()==expected,"Amiga helper deadline shares origin clock");
        CHECK(patari_now_us()==expected,"Atari helper deadline shares origin clock");
    }
    present_set_tick_clock(PRESENT_TICK_HOST,20000);
    {uint64_t start=pamiga_now_us();vm_time+=500000;CHECK(pamiga_now_us()==start,"paused host animation ignores VM query costs");
     host_time+=20000;CHECK(pamiga_now_us()-start==20000,"one PAL host tick advances twenty milliseconds");
     CHECK(patari_now_us()==pamiga_now_us(),"native profiles stay in one live clock domain");}
    CHECK(vm_time==501000,"presentation clock cannot advance emulated state");
    printf("native_clock: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
