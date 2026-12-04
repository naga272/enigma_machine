### Registri dell'RTL8139

Fonte: datasheet Realtek RTL8139C(L), Rev. 1.6 (29/12/2005), cap. 6 "Register Descriptions", pp. 9-20 ([PDF](https://people.freebsd.org/~wpaul/RealTek/spec-8139c%28160%29.pdf)). QEMU emula un RTL8139C+, che in modalità C usa gli stessi registri.

I registri stanno nello spazio I/O che parte da BAR0 (`io_base`): si accede a `io_base + offset` con `in`/`out` della stessa dimensione del registro (8, 16 o 32 bit).

Prima di usarli servono due bit del Command register PCI (offset 0x04 del config space), impostati da `pci_enable_device()`:
- bit 0, I/O Space: la CPU può usare `in`/`out` su BAR0;
- bit 2, Bus Master: la scheda può leggere e scrivere la RAM via DMA, cioè i buffer TX e RX.

I buffer si passano alla scheda come indirizzi fisici. Il kernel usa il paging identity mapped (virtuale = fisico), quindi basta l'indirizzo dell'array.

#### Mappa

| Offset | Nome | Dim. | A cosa serve | Valore nel driver |
|---|---|---|---|---|
| 0x00-0x05 | IDR0-5 | 6 x 8 bit | MAC address, caricato dalla EEPROM all'accensione | solo letto |
| 0x08-0x0F | MAR0-7 | 8 x 8 bit | filtro hash dei multicast | non scritto |
| 0x10-0x1F | TSD0-3 | 4 x 32 bit | stato e lunghezza di ogni descrittore TX | `len` |
| 0x20-0x2F | TSAD0-3 | 4 x 32 bit | indirizzo del buffer di ogni descrittore TX | `tx_buffer[i]` |
| 0x30 | RBSTART | 32 bit | indirizzo del ring RX | `rx_buffer` |
| 0x37 | CR | 8 bit | reset, accensione di RX/TX, ring vuoto | `0x10`, poi `0x0C` |
| 0x38 | CAPR | 16 bit | fin dove il driver ha letto il ring | `cur_rx - 16` |
| 0x3A | CBR | 16 bit | dove la scheda scriverà il prossimo byte | solo debug |
| 0x3C | IMR | 16 bit | quali eventi generano un IRQ | `0x0000` |
| 0x3E | ISR | 16 bit | eventi successi | `0x0001` per azzerare ROK |
| 0x40 | TCR | 32 bit | configurazione TX | non scritto |
| 0x44 | RCR | 32 bit | configurazione RX | `0x9F` |
| 0x4C | MPC | 32 bit (24 validi) | pacchetti persi per FIFO RX piena | solo debug |
| 0x50 | 9346CR | 8 bit | sblocca la scrittura dei registri CONFIG | non scritto |
| 0x52 | CONFIG1 | 8 bit | LED, Wake-on-LAN, power management | `0x00` |

#### CONFIG1 e 9346CR (0x52, 0x50) - datasheet 6.9 e 6.11

Bit di CONFIG1 sull'RTL8139C: 7-6 LEDS (modo dei LED), 5 DVRLOAD (driver caricato), 4 LWACT (forma del segnale sul pin LWAKE, usato dal Wake-on-LAN), 3 MEMMAP e 2 IOMAP (sola lettura), 1 VPD, 0 PMEn (power management).

`reset_rtl8139()` scrive `0x00`: è il passo "power on" dei tutorial, ma su questo chip non fa quello che sembra.
- I registri CONFIG si scrivono solo dopo aver messo a 11 i bit 7-6 di 9346CR (`0xC0`, config write enable). Il driver non lo fa, quindi sull'RTL8139C e in QEMU la scrittura viene ignorata.
- Sui chip vecchi (RTL8139 e 8139A) i bit 0-1 di CONFIG1 sono PWRDN e SLEEP, e scrivere 0 toglie il chip dal risparmio energetico. La riga serve per loro.
- LWACT e LWPTN non accendono la scheda: decidono solo la forma del segnale sul pin LWAKE (attivo alto o basso, livello o impulso).

#### CR - Command Register (0x37) - datasheet 6.4

| Bit | Nome | Significato |
|---|---|---|
| 4 | RST | 1 = reset software: spegne RX e TX, svuota le FIFO, TX riparte dal descrittore 0, ring RX vuoto. MAC e config PCI restano. Torna a 0 da solo a reset finito |
| 3 | RE | 1 = ricezione accesa |
| 2 | TE | 1 = trasmissione accesa |
| 0 | BUFE | sola lettura, 1 = nessun pacchetto nel ring RX |

- `0x10` in `reset_rtl8139()`, poi si aspetta che RST torni a 0: il datasheet chiede che il reset sia finito prima di accendere RX e TX.
- `0x0C` = RE (0x08) + TE (0x04), in `init_rx_buffer_rtl8139()` e in `power_on()`.
- `recv_rtl8139()` aspetta che BUFE vada a 0.
- Dopo il reset la scheda riparte dal descrittore 0 e dal ring vuoto, per questo `cur_tx` e `cur_rx` partono da 0.

#### RBSTART (0x30) e RCR (0x44) - datasheet 6.8

RBSTART contiene l'indirizzo del ring RX in cui la scheda scrive i pacchetti via DMA: `rx_buffer`. La dimensione del ring si sceglie in RCR.

| Bit | Nome | Significato | Nel driver |
|---|---|---|---|
| 27-24 | ERTH | soglia della ricezione anticipata (early rx) | 0 = spenta |
| 17 | MulERINT | modo dell'interrupt early rx | 0 |
| 16 | RER8 | da che lunghezza si ricevono i pacchetti con errore: 1 = 8 byte, 0 = 64 byte (non conta se AR o AER sono attivi) | 0 |
| 15-13 | RXFTH | byte nella FIFO RX prima di iniziare la DMA: 000 = 16 ... 110 = 1024, 111 = pacchetto intero | 000 |
| 12-11 | RBLEN | dimensione del ring: 00 = 8K+16, 01 = 16K+16, 10 = 32K+16, 11 = 64K+16 | 00 |
| 10-8 | MXDMA | burst DMA massimo: 000 = 16 byte ... 110 = 1024, 111 = illimitato | 000 |
| 7 | WRAP | cosa fare a fine ring (vedi sotto) | 1 |
| 6 | 9356SEL | tipo di EEPROM, sola lettura | - |
| 5 | AER | accetta i pacchetti con errori (CRC, allineamento, collisioni) | 0 |
| 4 | AR | accetta i runt: sotto 64 byte, almeno 8 | 1 |
| 3 | AB | accetta i broadcast | 1 |
| 2 | AM | accetta i multicast che passano il filtro MAR0-7 | 1 |
| 1 | APM | accetta i pacchetti per il nostro MAC | 1 |
| 0 | AAP | accetta i pacchetti per qualsiasi MAC (promiscuo) | 1 |

Valore: `0x9F`.
- **Filtri**: AAP fa arrivare anche il traffico per altri MAC, utile per il debug. Per il funzionamento normale bastano APM e AB (le richieste ARP sono broadcast). AM usa l'hash in MAR0-7, che il driver dovrebbe inizializzare e oggi non tocca.
- **WRAP = 1**: se un pacchetto arriva alla fine del ring, la scheda continua a scrivere dopo la fine invece di ripartire dall'inizio, così il pacchetto resta contiguo. Il datasheet chiede almeno 1,5K di spazio dopo il ring per il resto del pacchetto, ed è a questo che serve il margine in fondo a `RX_BUFFER`. Il pacchetto successivo riparte dall'offset dove è finito questo, modulo la dimensione del ring. Con il ring da 64K il bit è ignorato.
- **RXFTH e MXDMA a 000** (16 byte) sono i valori più bassi: in QEMU non cambia nulla, su hardware vero vogliono dire tanti trasferimenti piccoli.

#### IMR e ISR (0x3C, 0x3E) - datasheet 6.5 e 6.6

Stessi bit nei due registri:

| Bit | Nome | Evento |
|---|---|---|
| 15 | SERR | errore di sistema sul bus PCI |
| 14 | TimeOut | il timer TCTR ha raggiunto TimerInt |
| 13 | LenChg | cambiata la lunghezza del cavo |
| 6 | FOVW | overflow della FIFO RX |
| 5 | PUN/LinkChg | CAPR scritto con ring vuoto, o cambio di stato del link |
| 4 | RXOVW | ring RX pieno |
| 3 | TER | invio fallito per troppe collisioni |
| 2 | TOK | invio completato |
| 1 | RER | ricevuto un pacchetto con errore di CRC o di allineamento |
| 0 | ROK | ricevuto un pacchetto buono |

- **ISR** registra gli eventi anche con l'IRQ spento. Un bit si azzera scrivendoci 1, scrivere 0 non cambia niente. Per questo `recv_rtl8139()` scrive `0x0001` (azzera solo ROK) e `check_isr()` riscrive il valore letto (azzera tutti i bit che erano a 1).
- **IMR**: 1 = quell'evento alza l'IRQ. Valore `0x0000`, perché il driver fa polling su CR.BUFE. Il datasheet parla di IMR azzerato solo per il reset hardware, quindi lo scriviamo comunque. Con IMR diverso da 0 bisogna gestire l'IRQ della scheda (in QEMU l'11, vettore 0x2B) e azzerare ISR, altrimenti l'interrupt continua ad arrivare.

#### TSAD0-3, TSD0-3 e TCR (0x20, 0x10, 0x40) - datasheet 6.2 e 6.7

La scheda ha 4 descrittori TX e li usa a turno: 0, 1, 2, 3, 0... Ogni descrittore ha un TSAD (indirizzo del buffer da cui la scheda legge il pacchetto) e un TSD (stato e lunghezza). I TSAD si scrivono una volta sola in `init_tx_buffer_rtl8139()`, perché ogni descrittore ha il suo `tx_buffer[i]`. Il driver segue lo stesso turno con `cur_tx`.

TSD si scrive solo a 32 bit:

| Bit | Nome | Significato |
|---|---|---|
| 31 | CRS | portante persa durante l'invio |
| 30 | TABT | invio interrotto |
| 29 | OWC | collisione fuori finestra |
| 28 | CDH | CD heart beat (a 100 Mbps resta 0) |
| 27-24 | NCC | numero di collisioni |
| 21-16 | ERTXTH | byte nella FIFO TX prima di iniziare l'invio: 0 = 8, poi multipli di 32 |
| 15 | TOK | invio completato senza errori |
| 14 | TUN | la FIFO TX si è svuotata durante l'invio |
| 13 | OWN | 1 = la scheda ha finito di leggere il buffer, slot libero |
| 12-0 | SIZE | lunghezza del pacchetto in byte |

- `send_rtl8139()` aspetta OWN = 1, copia il pacchetto in `tx_buffer[i]` e scrive `len` in TSD. Scrivere SIZE con OWN a 0 fa partire l'invio e azzera i bit di stato. Dopo il reset OWN vale 1 su tutti i descrittori, quindi sono tutti liberi.
- ERTXTH resta 0 (8 byte): in QEMU va bene, su hardware vero una soglia più alta evita gli underrun.
- Il datasheet non documenta nessun bit per il padding automatico, e il driver Linux allunga a mano i frame sotto i 60 byte: conviene fare lo stesso prima di scrivere SIZE.

TCR il driver non lo scrive, quindi resta com'è dopo il reset. I campi utili:

| Bit | Nome | Significato |
|---|---|---|
| 30-26, 23 | HWVERID | versione del chip, sola lettura (QEMU risponde come RTL8139C+) |
| 25-24 | IFG | pausa fra due frame, solo 11 rispetta IEEE 802.3 |
| 18-17 | LBK1-0 | 00 = normale, 11 = loopback (i pacchetti non escono sul cavo) |
| 16 | CRC | 0 = la scheda aggiunge il CRC, 1 = no |
| 10-8 | MXDMA | burst DMA TX massimo: 000 = 16 byte ... 111 = 2048 byte |
| 7-4 | TXRR | tentativi prima di rinunciare per troppe collisioni: 16 + 16 * TXRR |

`TCR_LOOPBACK` in `rtl8139.h` corrisponde a LBK1-0 = 11: serve per provare TX e RX senza rete (oggi non è usato).

#### Header dei pacchetti ricevuti - datasheet 6.1

Davanti a ogni pacchetto la scheda scrive nel ring 4 byte: 16 bit di stato, poi 16 bit di lunghezza.

| Bit | Nome | Significato |
|---|---|---|
| 15 | MAR | multicast |
| 14 | PAM | destinazione = il nostro MAC |
| 13 | BAR | broadcast |
| 5 | ISE | simbolo non valido (solo 100BASE-TX) |
| 4 | RUNT | pacchetto sotto i 64 byte |
| 3 | LONG | pacchetto oltre i 4K |
| 2 | CRC | CRC sbagliato |
| 1 | FAE | errore di allineamento del frame |
| 0 | ROK | pacchetto buono |

La lunghezza comprende i 4 byte di CRC in coda al frame. Il pacchetto successivo parte allineato a 4 byte, da cui `(offset + len + 4 + 3) & ~3`.

#### CAPR, CBR e MPC (0x38, 0x3A, 0x4C) - datasheet cap. 6, p. 9

- **CBR** (sola lettura): dove la scheda scriverà il prossimo byte nel ring. È il puntatore di scrittura.
- **CAPR**: fin dove il driver ha letto. È il puntatore di lettura: la scheda non lo supera, così non sovrascrive pacchetti non ancora letti.
- CAPR è sfasato di 16: il suo valore iniziale è `0xFFF0`, cioè 0 - 16. La scheda prende come punto di lettura CAPR + 16 (in QEMU `RxBufPtr = (CAPR + 16) % 8192`). Per questo dopo ogni pacchetto il driver scrive `cur_rx - 16`. Scrivendo 0 la scheda leggerebbe da 16: vedrebbe solo 16 byte liberi e scarterebbe i pacchetti.
- **MPC**: pacchetti scartati perché la FIFO RX era piena. Valgono i 24 bit bassi; si azzera con il reset software o scrivendoci un valore qualsiasi.

CBR e MPC si leggono solo nel dump di debug di `recv_rtl8139()`.