#ifndef TIMER_H
#define TIMER_H

#include "config.h"

// cronometro basato sul tsc: va usato dopo tsc_calibrate()
typedef struct crono {
    const char* name;
    u64 start;          // cicli tsc alla partenza
} crono_t;


void crono_start(crono_t* c, const char* name);
u32  crono_stop_us(crono_t* c);     // us dalla partenza, 0 se tsc non calibrato
void crono_print(crono_t* c);       // "<nome>: <n> us"
void crono_print_ms(crono_t* c);    // "<nome>: <n> ms"

extern void crono_start(crono_t* c, const char* name);
extern u32  crono_stop_us(crono_t* c);
extern void crono_print(crono_t* c);
extern void crono_print_ms(crono_t* c);


/*
* TIME_REQ(funzione, argomenti...): chiama la funzione.
* con DEBUG_BOOT (config.h) la cronometra e stampa il tempo in us,
* senza e' solo la chiamata (costo zero).
* il ';' lo mette chi la usa: TIME_REQ(rtc_get_time, &t);
* __c: nome che non va in conflitto con gli argomenti di chi la usa
*/
#ifdef DEBUG_BOOT
    #define TIME_REQ(foo, ...)          \
        do {                            \
            crono_t __c;                \
            crono_start(&__c, #foo);    \
            foo(__VA_ARGS__);           \
            crono_print(&__c);          \
        } while (0)
#else
    #define TIME_REQ(foo, ...) foo(__VA_ARGS__)
#endif

#endif
