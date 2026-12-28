#include "utilities/shell/ping/ping.h"
#include "utilities/shell/command.h"
#include "utilities/video/kprintf.h"
#include "utilities/string/string.h"
#include "utilities/net/net.h"
#include "utilities/net/ethernet/ethernet.h"
#include "utilities/idt/body_int/master/pit.h"
#include "utilities/net/internet/icmp/icmp.h"
#include "utilities/time/tsc/tsc.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("comando PING");


/*
* ping: NUM_PING echo request verso un ip, 1 secondo di attesa per ognuna.
* la reply la segnala il layer icmp chiamando ping_reply()
*/
#define NUM_PING 4
#define PING_TIMEOUT_TICKS (1 * HZ)
#define PING_ID 0xE1A0

static volatile u16 ping_last_seq = 0;



void ping_reply(u32 src, u16 id, u16 seq)
{
    // da chiamare per ogni echo reply (type 0) ricevuta, id e seq in ordine host
    (void) src;
    if (id == PING_ID)
        ping_last_seq = seq;
}


O3 ainline i32 parse_ipv4(const char* s, u32* ip_out)
{
    // "a.b.c.d" -> u32 in ordine host (come ip_to_u32), -1 se non e' un ip
    u32 ip = 0;

    for (u8 part = 0; part < 4; part++) {
        u32 val = 0;
        u8 digits = 0;

        while (*s >= '0' && *s <= '9') {
            val = val * 10 + (u32) (*s++ - '0');
            if (++digits > 3 || val > 255)
                return -1;
        }

        if (!digits)
            return -1;

        ip = (ip << 8) | val;

        if (part < 3 && *s++ != '.')
            return -1;
    }

    if (*s != '\0' && *s != ' ')
        return -1;

    *ip_out = ip;
    return 0;
}


u8 ping(void)
{
    u32 dst;

    if (parse_ipv4(cmd_args, &dst) < 0) {
        kprintf("\nuso: PING a.b.c.d\n>>> ");
        return 1;
    }

    u8* ip = (u8*) &dst;
    kprintf("\nPING %d.%d.%d.%d\n", ip[3], ip[2], ip[1], ip[0]);

    u8 received = 0;

    for (u16 seq = 1; seq <= NUM_PING; seq++) {
        u64 t0 = rdtsc();
        ping_last_seq = 0;
        u32 start = pit_ticks;

        // se manca la route o l'arp non risponde, ipv4_send fallisce
        if (icmp_send(dst, ICMP_ECHO_REQUEST, 0, PING_ID, seq, "enigmaos", 8) < 0) {
            kprintf("seq %d: invio fallito\n", seq);
            continue;
        }

        while (ping_last_seq != seq && pit_ticks - start < PING_TIMEOUT_TICKS)
            ethernet_recv();

        i32 ms = (rdtsc() - t0) / tsc_per_ms;
        if (ping_last_seq == seq) {
            received++;
            kprintf(
                "reply da %d.%d.%d.%d: seq %d tempo %d ms\n",
                ip[3], ip[2], ip[1], ip[0], seq, ms
            );
        } else {
            kprintf("seq %d: timeout\n", seq);
        }

        // una request al secondo, come ping
        while (pit_ticks - start < PING_TIMEOUT_TICKS) {
            ethernet_recv();
            asm volatile("hlt");
        }
    }

    kprintf("%d inviati, %d ricevuti\n>>> ", NUM_PING, received);
    return 1;
}
