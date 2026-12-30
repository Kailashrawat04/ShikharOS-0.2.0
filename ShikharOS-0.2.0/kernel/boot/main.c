#include "devices.h"
#include "os.h"
#define REQUEST __attribute__((used, section(".limine_requests")))
__attribute__((used, section(".limine_requests_start"))) static volatile uint64_t begin_marker[] =
    LIMINE_REQUESTS_START_MARKER;
REQUEST static volatile uint64_t revision[] = LIMINE_BASE_REVISION(6);
REQUEST static volatile struct limine_framebuffer_request graphics = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID};
REQUEST static volatile struct limine_memmap_request mem = {.id = LIMINE_MEMMAP_REQUEST_ID};
REQUEST static volatile struct limine_hhdm_request hhdm = {.id = LIMINE_HHDM_REQUEST_ID};
REQUEST static volatile struct limine_executable_address_request image = {
    .id = LIMINE_EXECUTABLE_ADDRESS_REQUEST_ID};
REQUEST static volatile struct limine_firmware_type_request fw = {
    .id = LIMINE_FIRMWARE_TYPE_REQUEST_ID};
__attribute__((used, section(".limine_requests_end"))) static volatile uint64_t end_marker[] =
    LIMINE_REQUESTS_END_MARKER;

uint64_t direct_map;
const char *firmware = "unknown";

_Noreturn void kmain(void) {
    if (!LIMINE_BASE_REVISION_SUPPORTED(revision) || !image.response) {
#if defined(__x86_64__)
        platform_init(0, 0);
        panic("boot_protocol");
#else
        halt();
#endif
    }
    platform_init(image.response->physical_base, image.response->virtual_base);
    if (fw.response) {
        switch (fw.response->firmware_type) {
        case LIMINE_FIRMWARE_TYPE_X86BIOS:
            firmware = "BIOS";
            break;
        case LIMINE_FIRMWARE_TYPE_EFI32:
            firmware = "UEFI32";
            break;
        case LIMINE_FIRMWARE_TYPE_EFI64:
            firmware = "UEFI";
            break;
        case LIMINE_FIRMWARE_TYPE_SBI:
            firmware = "SBI";
            break;
        }
    }
    if (graphics.response && graphics.response->framebuffer_count)
        display_init(graphics.response->framebuffers[0]);
    traps_init();
    if (!hhdm.response)
        panic("no_direct_map");
    direct_map = hhdm.response->offset;
    struct limine_memmap_response *map = mem.response;
#ifdef TEST_BAD_MAP
    map = NULL;
#endif
    if (!memory_init(map))
        panic("memory_map");
    display_color(0x72e6c5);
    line("SHIKHAR BOOT OK");
    display_color(0xd5e4ee);
    say("stage=boot event=entry result=ok arch=" ARCH_NAME " firmware=");
    line(firmware);
#ifdef TEST_FIRST_BOOT
    halt();
#endif
#ifdef TEST_FAULT
#if defined(__x86_64__)
    __asm__ volatile("ud2");
#elif defined(__aarch64__)
    __asm__ volatile("brk #0");
#else
    __asm__ volatile("ebreak");
#endif
#endif
    if (!memory_test())
        panic("allocator");
    say("stage=mm event=selftest result=ok free_kib=");
    number(free_pages() * 4);
    put('\n');
#ifdef __x86_64__
    timer_init();
    line(timer_ticks >= 2 ? "stage=timer event=pit result=ok"
                          : "stage=timer event=pit result=polling");
#endif
    devices_init(image.response->physical_base, image.response->virtual_base);
    home_mount();
    say("stage=storage home=");
    line(home_status());
    line(ethernet_mac() ? "stage=net virtio=ready" : "stage=net virtio=absent");
    monitor();
}
