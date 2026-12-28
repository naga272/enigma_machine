#include "utilities/io/io.h"
#include "utilities/audio/audio.h"
#include "utilities/memory/heap/malloc.h"
#include "utilities/video/kprintf.h"


/*

https://wiki.osdev.org/AC97

*/

// bar0, 16 bit
#define RESET       0x00    // mixer ai valori iniziali
#define MASTER_VOL  0x02    // bit 15 = muto
#define VENDOR_ID1  0x7C
#define VENDOR_ID2  0x7E

// bar1, 32 bit
#define GLOB_CNT    0x2C
#define GLOB_STA    0x30

#define GLOB_CNT_COLD_RESET (1 << 1)    // 1 = fuori dal reset
#define GLOB_STA_CODEC_READY (1 << 8)   // 1 = codec primario pronto



/*

Il codec (coder/decoder) e' il chip che fa da traduttore tra numeri e suono:

in uscita (DAC):
prende i campioni digitali e li trasforma in una tensione elettrica, che muove le casse;
in ingresso (ADC):
fa il contrario con il microfono.

Contiene anche il mixer, cioè i volumi e il muto.

Una scheda AC97 e' fatta di due pezzi:
RAM --DMA--> controller --AC-link--> codec --analogico--> casse
             (BAR1)                  (BAR0)


DMA (direct Memory Access) meccanismo che permette a un dispositivo hardware di scrivere/leggere
direttamente dalla RAM

Controller (Bus Master): è integrato nel chipset della scheda madre,
permette di gestire i buffer audio, volume digitale e registri di controllo del flusso

gate attraverso cui il driver parla con il controller

*/

// letture di GLOB_STA prima di rinunciare
#define CODEC_MAX_TRY 1000000


#define PCM_VOL      0x18
#define VOL_MUTE     (1 << 15)
#define VOL_MAX_ATT  31
#define PCM_VOL_0DB  0x0808

// 0x10	    outl	indirizzo della lista bdl
#define PO_BDBAR  0x10

// 0x15	    outb	indice dell'ultimo descrittore valido
#define PO_LVI    0x15

//	0x1B	outb	bit 0 = parti, bit 1 = reset del canale
#define PO_CR     0x1B

#define CR_RUN    (1 << 0)
#define CR_RESET  (1 << 1)

#define BDL_LEN         32

// u16
#define BD_MAX_SAMPLES  0xFFFE


extern void set_message_x_panic(uchar*);


O3 u8 ac97_wait_codec(ac97_t* ac97)
{
    // 1 se il codec e' pronto, 0 se non risponde
    for (u32 i = 0; i < CODEC_MAX_TRY; i++)
        if (insl(ac97->bar1 + GLOB_STA) & GLOB_STA_CODEC_READY)
            return 1;

    return 0;
}


O3 uchar* ac97_name_device(struct pci_device *dev)
{
    return (uchar*) "ac97";
}


O3 uchar* ac97_name_vendor(struct pci_device *dev)
{
    return (uchar*) "Intel Corporation";
}


O3 u16 get_bar0(struct pci_device* dev)
{
    ac97_t* ac97 = (ac97_t*) dev->priv;
    return ac97->bar0;
}


O3 u16 get_bar1(struct pci_device* dev)
{
    ac97_t* ac97 = (ac97_t*) dev->priv;
    return ac97->bar1;
}


O3 void ac97_set_volume(struct pci_device* dev, u8 percent)
{
    /*
    La scheda audio ragiona quanto abbassazre, non quanto forte
    0 -> massimo volume
    31 -> abbassa al massimo il volume
    */
    ac97_t* ac97 = (ac97_t*) dev->priv;

    if (percent > 100)
        percent = 100;

    ac97->percent = percent;

    if (percent == 0) {
        outw(ac97->bar0 + MASTER_VOL, VOL_MUTE);
        return;
    }

    // 100% = 0 (massimo volume)
    // 0% = 31 (volume minimo)
    u16 att = (100 - percent) * VOL_MAX_ATT / 100;

    /*
    (att << 8) | att
    Rappresenta l'attenuazione nei due lati delle cuffie:
    [   (att << 8)   |     att      ]
    [ cassa sinistra | cassa destra ]
    */
    outw(ac97->bar0 + MASTER_VOL, (att << 8) | att);
    outw(ac97->bar0 + PCM_VOL, PCM_VOL_0DB);
}


O3 u8 ac97_get_volume(struct pci_device* dev)
{
    return ((ac97_t*) dev->priv)->percent;
}


O3 void ac97_stop(struct pci_device* dev)
{

    /*
    PO_BDBAR	0x10	outl	indirizzo della lista bdl
    PO_LVI	    0x15	outb	indice dell'ultimo descrittore valido
    PO_CR	    0x1B	outb	bit 0 = parti, bit 1 = reset del canale
    */

    ac97_t* ac97 = (ac97_t*) dev->priv;

    // ferma il dma
    outb(ac97->bar1 + PO_CR, 0);

    // azzera il canale
    outb(ac97->bar1 + PO_CR, CR_RESET);

    // la scheda rimette il bit a 0 quando ha finito
    for (u32 i = 0; i < CODEC_MAX_TRY; i++)
        if (!(insb(ac97->bar1 + PO_CR) & CR_RESET))
            break;
}


O3 i32 ac97_play(struct pci_device* dev, i16* samples, u32 tot)
{
    /*
    PO_BDBAR	0x10	outl	indirizzo della lista bdl
    PO_LVI	    0x15	outb	indice dell'ultimo descrittore valido
    PO_CR	    0x1B	outb	bit 0 = parti, bit 1 = reset del canale

    indice:   0      1      2      3       4       5
            [8000] [8000] [8000] [8000] [-8000] [-8000] ...
              S      D      S      D       S        D
            | istante 0 | | istante 1 | |  istante 2  |
            ^
         samples

    Il valore di samples[idx] (per esempio 8000) dice in che posizione deve
    stare la membrana della cassa. La membrana serve a spingere l'aria e quello
    sarebbe il suono

    Una sola posizione non produce rumore, ma alternando in piu istanti si:
    Istante	    Quando	            Sinistra	Destra
    0	        dopo 0,00000 s	    samples[0]	samples[1]
    1	        dopo 0,00002 s	    samples[2]	samples[3]
    2	        dopo 0,00004 s  	samples[4]	samples[5]

    0,00002 -> 20 microsecondi

     8000  ->  spostata in avanti
        0  ->  ferma al centro
    -8000  ->  spostata indietro
    */

    ac97_t* ac97 = (ac97_t*) dev->priv;

    // tot dispari = manca un campione a una delle due casse
    if (!samples || tot == 0 || (tot & 1) || tot > BDL_LEN * BD_MAX_SAMPLES)
        return -EINVARG;

    ac97_stop(dev);

    u8 n = 0;
    while (tot > 0) {
        u32 len = tot > BD_MAX_SAMPLES ? BD_MAX_SAMPLES : tot;

        ac97->bdl[n].addr = (u32) samples;
        ac97->bdl[n].samples = (u16) len;
        ac97->bdl[n].flags = 0;

        samples += len;
        tot -= len;
        n++;
    }

    outl(ac97->bar1 + PO_BDBAR, (u32) ac97->bdl);
    outb(ac97->bar1 + PO_LVI, n - 1);
    outb(ac97->bar1 + PO_CR, CR_RUN);
    return 0;
}


O3 void init_ac97(struct pci_device *dev)
{
    for (u8 i = 0; i < 2; i++) {
        if (dev->bar[i].type != 1 || dev->bar[i].addr == 0) {
            kprintf("ac97: bar%d non valido\n", i);
            return;
        }
    }

    ac97_t* ac97 = (ac97_t*) kmalloc(sizeof(ac97_t));
    if (!ac97)
        set_message_x_panic((uchar*) "impossibile creare ac97_t\n");

    audio_ops_t* ops = (audio_ops_t*) kmalloc(sizeof(audio_ops_t));
    if (!ops) {
        kfree(ac97);
        set_message_x_panic((uchar*) "impossibile creare metodi audio_ops_t\n");
    }

    ac97->bar0 = (u16) dev->bar[0].addr;
    ac97->bar1 = (u16) dev->bar[1].addr;

    outl(ac97->bar1 + GLOB_CNT, GLOB_CNT_COLD_RESET);

    // la scheda senza codec non si puo usare
    if (!ac97_wait_codec(ac97)) {
        kprintf("ac97: il codec non risponde\n");
        kfree(ac97);
        kfree(ops);
        return;
    }

    outw(ac97->bar0 + RESET, 1);

    ops->get_name_dev = ac97_name_device;
    ops->get_vendor_dev = ac97_name_vendor;

    ops->get_bar0 = get_bar0;
    ops->get_bar1 = get_bar1;

    ops->set_volume = ac97_set_volume;
    ops->get_volume = ac97_get_volume;

    ops->play = ac97_play;
    ops->stop = ac97_stop;

    dev->priv = ac97;
    dev->priv_methods = (void*) ops;

    kprintf(
        "ac97: master vol %x, codec %x %x\n",
        insw(ac97->bar0 + MASTER_VOL),
        insw(ac97->bar0 + VENDOR_ID1),
        insw(ac97->bar0 + VENDOR_ID2)
    );
}
