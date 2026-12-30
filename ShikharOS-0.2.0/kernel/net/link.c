#include "devices.h"
/* QEMU LAN diagnostics. Only broadcast DHCP discovery and address resolution
   of the configured virtual gateway. We never request or renew a lease. */
static const uint8_t gateway[4] = {10, 0, 2, 2}, client[4] = {10, 0, 2, 15};
static uint8_t gateway_mac[6], rxbuf[1600], offer[4];
static bool resolved, offered;
static uint32_t xid = 0x53484b00;
static uint16_t be16(const uint8_t *p) {
    return (p[0] << 8) | p[1];
}
static void put16(uint8_t *p, unsigned n) {
    p[0] = n >> 8;
    p[1] = n;
}
static uint16_t checksum(const uint8_t *p, unsigned n) {
    uint32_t sum = 0;
    for (; n >= 2; n -= 2, p += 2)
        sum += be16(p);
    if (n)
        sum += p[0] << 8;
    while (sum >> 16)
        sum = (sum >> 16) + (sum & 65535);
    return (uint16_t)~sum;
}
static void address(const uint8_t *p, unsigned n) {
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < n; i++) {
        if (i)
            put(n == 6 ? ':' : '.');
        if (n == 6) {
            put(digits[p[i] >> 4]);
            put(digits[p[i] & 15]);
        } else
            number(p[i]);
    }
}
static void eth(uint8_t *p, unsigned proto) {
    memset(p, 255, 6);
    memcpy(p + 6, ethernet_mac(), 6);
    put16(p + 12, proto);
}
static bool is_reply(const uint8_t *p, unsigned n) {
    if (n < 42 || be16(p + 12) != 0x806 || memcmp(p, ethernet_mac(), 6))
        return false;
    const uint8_t *a = p + 14;
    if (be16(a) != 1 || be16(a + 2) != 0x800 || a[4] != 6 || a[5] != 4 || be16(a + 6) != 2 ||
        memcmp(a + 8, p + 6, 6) || memcmp(a + 14, gateway, 4) ||
        memcmp(a + 18, ethernet_mac(), 6) || memcmp(a + 24, client, 4))
        return false;
    memcpy(gateway_mac, a + 8, 6);
    return true;
}
static bool exchange(const uint8_t *packet, unsigned len,
                     bool (*match)(const uint8_t *, unsigned)) {
    if (!ethernet_send(packet, len))
        return false;
    for (unsigned i = 0; i < 800000; i++) {
        int n = ethernet_receive(rxbuf, sizeof rxbuf);
        if (n < 0)
            return false;
        if (n && match(rxbuf, n))
            return true;
        cpu_relax();
    }
    return false;
}
static bool arp(void) {
    uint8_t frame[60] = {0}, *a = frame + 14;
    eth(frame, 0x806);
    put16(a, 1);
    put16(a + 2, 0x800);
    a[4] = 6;
    a[5] = 4;
    put16(a + 6, 1);
    memcpy(a + 8, ethernet_mac(), 6);
    memcpy(a + 14, client, 4);
    memcpy(a + 24, gateway, 4);
    return exchange(frame, sizeof frame, is_reply);
}
static bool is_offer(const uint8_t *p, unsigned n) {
    if (n < 282 || be16(p + 12) != 0x800)
        return false;
    const uint8_t *ip = p + 14, *udp = ip + 20, *b = udp + 8;
    unsigned total = be16(ip + 2), size = be16(udp + 4);
    if (ip[0] != 0x45 || ip[9] != 17 || (be16(ip + 6) & 0x3fff) || total > n - 14 ||
        total != size + 20 || size < 248 || checksum(ip, 20) != 0 || be16(udp) != 67 ||
        be16(udp + 2) != 68 || b[0] != 2 || b[1] != 1 || b[2] != 6 || be16(b + 4) != (xid >> 16) ||
        be16(b + 6) != (xid & 65535) || memcmp(b + 28, ethernet_mac(), 6) ||
        memcmp(b + 236, "\x63\x82\x53\x63", 4))
        return false;
    for (unsigned i = 240; i < size - 8;) {
        unsigned key = b[i++];
        if (key == 255 || i >= size - 8)
            break;
        if (key == 0)
            continue;
        unsigned len = b[i++];
        if (len > size - 8 - i)
            return false;
        if (key == 53 && len == 1 && b[i] == 2) {
            memcpy(offer, b + 16, 4);
            return true;
        }
        i += len;
    }
    return false;
}
static bool discover(void) {
    uint8_t frame[342] = {0}, *ip = frame + 14, *udp = ip + 20, *b = udp + 8;
    eth(frame, 0x800);
    ip[0] = 0x45;
    put16(ip + 2, 328);
    ip[8] = 64;
    ip[9] = 17;
    memset(ip + 16, 255, 4);
    put16(ip + 10, checksum(ip, 20));
    put16(udp, 68);
    put16(udp + 2, 67);
    put16(udp + 4, 308);
    b[0] = 1;
    b[1] = 1;
    b[2] = 6;
    xid++;
    put16(b + 4, xid >> 16);
    put16(b + 6, xid);
    b[10] = 0x80;
    memcpy(b + 28, ethernet_mac(), 6);
    memcpy(b + 236, "\x63\x82\x53\x63\x35\x01\x01\xff", 8);
    return exchange(frame, sizeof frame, is_offer);
}
const char *net_status(void) {
    if (!ethernet_mac())
        return "No virtual adapter";
    if (resolved && offered)
        return "ARP + DHCP offer verified";
    if (resolved)
        return "Gateway MAC resolved";
    if (offered)
        return "DHCP offer verified";
    return "Adapter ready";
}
void net_probe(void) {
    offered = ethernet_mac() && discover();
    resolved = ethernet_mac() && arp();
}
void net_command(const char *arg) {
    if (*arg && !equal(arg, "test")) {
        line("Usage: net [test]");
        return;
    }
    if (!ethernet_mac()) {
        line(net_status());
        return;
    }
    say("virtio-net  ");
    address(ethernet_mac(), 6);
    put('\n');
    if (*arg)
        net_probe();
    say("Status: ");
    line(net_status());
    if (offered) {
        say("DHCP offer: ");
        address(offer, 4);
        line(" (probe only)");
    }
    if (resolved) {
        say("ARP: ");
        address(gateway, 4);
        say(" is at ");
        address(gateway_mac, 6);
        put('\n');
    }
    if (!*arg)
        line("Use net test to check the QEMU LAN.");
    else if (!resolved || !offered)
        line("One or more probes timed out.");
}
