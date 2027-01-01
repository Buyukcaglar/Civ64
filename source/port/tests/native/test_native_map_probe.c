/* Bounded ordinary-probe allocation/copy regression, no game or UI. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#include <time.h>
#undef memcpy
#undef memmove
#define main native_modal_fixture_unused_main
#include "test_native_modal.c"
#undef main
static uint64_t copy_calls,copy_bytes;
void *native_probe_memcpy(void *dst,const void *src,size_t n)
{copy_calls++;copy_bytes+=n;return memcpy(dst,src,n);}
void *native_probe_memmove(void *dst,const void *src,size_t n)
{copy_calls++;copy_bytes+=n;return memmove(dst,src,n);}
static double seconds(void)
{
#ifdef _WIN32
    LARGE_INTEGER counter,frequency;QueryPerformanceCounter(&counter);QueryPerformanceFrequency(&frequency);
    return (double)counter.QuadPart/(double)frequency.QuadPart;
#else
    return (double)clock()/CLOCKS_PER_SEC;
#endif
}
int main(int argc,char **argv)
{
    PamigaModal modal;PamigaCanvas map;ObsProbe probe;unsigned i,pairs=100,allocs;uint64_t bytes,copies,copied;double begin,elapsed;
    if(argc>1)pairs=(unsigned)atoi(argv[1]);if(pairs<1||pairs>1000)return 2;
    atlas.width=320;atlas.height=200;atlas.pixels=host_alloc(64000);memset(atlas.pixels,7,64000);font.height=8;
    for(i=0;i<256;i++){atlas.rgb[3*i]=(uint8_t)(17*i);atlas.rgb[3*i+1]=(uint8_t)(11*i);atlas.rgb[3*i+2]=(uint8_t)(7*i);}
    if(!pamiga_modal_init(&modal,(const PamigaAssets *)&fixture)||!pamiga_canvas_init(&map,1280,764))return 3;
    setup(&modal,0,0);strcpy(wnd[1].cls,"CivMap");wnd[1].text[0]=0;shown_view=PAMIGA_VIEW_PLAY;
    pamiga_canvas_palette(&map,atlas.rgb);for(i=0;i<1280u*764u;i++)map.pixels[i]=(uint8_t)(i%16);
    (void)pamiga_canvas_peek(&map);memset(&probe,0,sizeof probe);probe.id=OBS_P_IsKeyPending;
    allocation_calls=0;allocation_bytes=copy_calls=copy_bytes=0;begin=seconds();
    for(i=0;i<pairs;i++){probe.phase=OBS_ENTER;pamiga_modal_probe(&modal,&probe,&map);probe.phase=OBS_EXIT;pamiga_modal_probe(&modal,&probe,&map);}
    elapsed=seconds()-begin;allocs=allocation_calls;bytes=allocation_bytes;copies=copy_calls;copied=copy_bytes;
    printf("{\"namespace\":\"%s\",\"pairs\":%u,\"probes\":%u,\"width\":1280,\"height\":764,\"allocations\":%u,\"allocated_bytes\":%llu,\"copy_calls\":%llu,\"copied_bytes\":%llu,\"seconds\":%.9f}\n",
#ifdef TEST_ATARI
        "Atari",
#else
        "Amiga",
#endif
        pairs,2*pairs,allocs,(unsigned long long)bytes,(unsigned long long)copies,(unsigned long long)copied,elapsed);
    CHECK(allocs==0&&copies==0,"ordinary map probes perform no parent snapshot allocation or copy");
    allocation_calls=0;allocation_bytes=copy_calls=copy_bytes=0;probe.id=OBS_P_GR_DialogOpen;probe.phase=OBS_ENTER;
    pamiga_modal_probe(&modal,&probe,&map);
    printf("{\"entry\":\"GR_DialogOpen\",\"allocations\":%u,\"allocated_bytes\":%llu,\"copy_calls\":%llu,\"copied_bytes\":%llu}\n",allocation_calls,(unsigned long long)allocation_bytes,(unsigned long long)copy_calls,(unsigned long long)copy_bytes);
    CHECK(modal.base.backdrop&&modal.base.backdrop==modal.opening[0].backdrop,"GR entry fallback shares the immutable opening backdrop");
    CHECK(allocation_bytes>=1280u*764u*4u&&allocation_bytes<2u*1280u*764u*4u,"GR entry allocates one full parent snapshot rather than two");
    CHECK(copy_bytes>=1280u*764u*4u&&copy_bytes<2u*1280u*764u*4u,"GR entry copies one full parent image rather than two");
    CHECK(pamiga_canvas_peek(&modal.base)->w==1280&&pamiga_canvas_peek(&modal.base)->h==764,"GR entry keeps full fallback extent");
    allocation_calls=0;allocation_bytes=copy_calls=copy_bytes=0;probe.phase=OBS_EXIT;pamiga_modal_probe(&modal,&probe,&map);probe.id=OBS_P_IsKeyPending;
    for(i=0;i<pairs;i++){probe.phase=OBS_ENTER;pamiga_modal_probe(&modal,&probe,&map);probe.phase=OBS_EXIT;pamiga_modal_probe(&modal,&probe,&map);}
    CHECK(allocation_calls==0&&copy_calls==0,"GR exit and subsequent ordinary probes perform zero snapshot work");
    printf("map_probe_checks: %d checks, %d failures\n",checks,failures);
    pamiga_canvas_free(&map);pamiga_modal_free(&modal);host_free(atlas.pixels);return failures?1:0;
}
