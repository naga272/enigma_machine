### Registri dell'Intel 82540EM (e1000)

Fonte: Intel, *PCI/PCI-X Family of Gigabit Ethernet Controllers Software Developer's Manual* (82540EP/EM, 82541xx, 82544GC/EI, 82545GM/EM, 82546GB/EB, 82547xx), Rev. 4.0, marzo 2009 ([PDF](https://www.intel.com/content/dam/doc/manual/pci-pci-x-family-gbe-controllers-software-dev-manual.pdf)). I numeri di sezione qui sotto sono di questo manuale: il cap. 3 descrive i descrittori, il 13 i registri, il 14 l'inizializzazione.

Il dispositivo `e1000` di QEMU emula l'82540EM: vendor 0x8086, device 0x100E (tabella 5-1). È anche la scheda di rete predefinita della macchina `pc` di QEMU e di VirtualBox (Intel PRO/1000 MT Desktop).

I registri non stanno nello spazio I/O come sull'RTL8139, ma in memoria: BAR0 è una finestra MMIO da 128 KB. Il driver accede a `mmio + offset` sempre a 32 bit, attraverso un puntatore `volatile` (`e1000_read()` e `e1000_write()`), così il compilatore non elimina e non accorpa nessun accesso.

Nel Command register PCI (offset 0x04 del config space) servono due bit, impostati da `pci_enable_device()`:
- bit 1, Memory Space: la CPU può accedere a BAR0. `pci_enable_device()` lo accende solo se il dispositivo ha almeno un BAR in memoria con indirizzo diverso da 0: un BAR a 0 vuol dire che il firmware non l'ha assegnato, e non va attivato. In QEMU lo accende già SeaBIOS, che assegna gli indirizzi dei BAR;
- bit 2, Bus Master: la scheda può leggere e scrivere la RAM via DMA, cioè descrittori e buffer.

Descrittori e buffer si passano alla scheda come indirizzi fisici. Il kernel usa il paging identity mapped (virtuale = fisico), quindi basta l'indirizzo dell'array.

#### Mappa

| Offset | Nome | Sezione | A cosa serve | Valore nel driver |
|---|---|---|---|---|
| 0x0000 | CTRL | 13.4.1 | reset, link | RST, poi SLU + ASDE |
| 0x0008 | STATUS | 13.4.2 | stato del link, velocità, duplex | non letto |
| 0x00C0 | ICR | 13.4.17 | eventi successi, si azzera leggendolo | letto una volta dopo il reset |
| 0x00D8 | IMC | 13.4.21 | spegne gli interrupt | `0xFFFFFFFF` |
| 0x0100 | RCTL | 13.4.22 | configurazione RX | `0x04008000`, poi `0x04008002` |
| 0x0400 | TCTL | 13.4.33 | configurazione TX | `0x000400F8`, poi `0x000400FA` |
| 0x0410 | TIPG | 13.4.34 | pausa fra due frame | `0x00A0280A` |
| 0x2800, 0x2804 | RDBAL, RDBAH | 13.4.25-26 | indirizzo dell'anello RX | `rx_desc`, 0 |
| 0x2808 | RDLEN | 13.4.27 | dimensione dell'anello RX in byte | 512 (32 descrittori) |
| 0x2810 | RDH | 13.4.28 | testa RX: la muove la scheda | 0 |
| 0x2818 | RDT | 13.4.29 | coda RX: la muove il driver | 31, poi l'ultimo descrittore letto |
| 0x3800, 0x3804 | TDBAL, TDBAH | 13.4.36-37 | indirizzo dell'anello TX | `tx_desc`, 0 |
| 0x3808 | TDLEN | 13.4.38 | dimensione dell'anello TX in byte | 128 (8 descrittori) |
| 0x3810 | TDH | 13.4.39 | testa TX: la muove la scheda | 0 |
| 0x3818 | TDT | 13.4.40 | coda TX: la muove il driver | 0, poi `cur_tx` dopo ogni invio |
| 0x5200-0x53FC | MTA | 13.5.1 | filtro hash dei multicast, 128 registri | tutti a 0 |
| 0x5400 | RAL0 | 13.5.2 | MAC, byte 0-3 | letto, poi riscritto |
| 0x5404 | RAH0 | 13.5.3 | MAC, byte 4-5, bit AV | letto, poi riscritto con AV = 1 |

#### CTRL - Device Control (0x0000) - manuale 13.4.1 e 14.3

| Bit | Nome | Significato |
|---|---|---|
| 26 | RST | 1 = reset di tutta la scheda tranne la config PCI: registri ai valori iniziali, anelli e FIFO vuoti. Torna a 0 da solo |
| 6 | SLU | Set Link Up: con il PHY interno deve valere 1, altrimenti il MAC non vede il link |
| 5 | ASDE | il MAC prende velocità e duplex dal PHY. Il manuale (14.3) chiede di accenderlo insieme a SLU |

- `reset_e1000()` spegne gli interrupt (IMC), scrive RST e aspetta che torni a 0. Il manuale chiede di aspettare circa 1 µs prima di rileggere CTRL o toccare altri registri.
- Dopo il reset la scheda rilegge la EEPROM, MAC compreso (5.6.1). Il driver aspetta 5 ms, come fa il driver Linux, prima che `init_rx_buffer_e1000()` riscriva RAL0 e RAH0.
- I ritardi sono scritture sulla porta 0x80 (quella dei codici POST), circa 1 µs l'una: è lo stesso trucco che usa Linux. Il PIT del kernel va a 20 Hz, cioè 50 ms per tick, troppo lento qui.
- `power_on_e1000()` accende SLU e ASDE, poi EN in RCTL e TCTL. È il passo che sull'RTL8139 fa `CR = 0x0C`.

#### IMC e ICR (0x00D8, 0x00C0) - manuale 13.4.21 e 13.4.17

- **IMC**: scrivere 1 in un bit spegne quell'interrupt, scrivere 0 non cambia niente. `0xFFFFFFFF` li spegne tutti: il driver fa polling sul bit DD dei descrittori, come l'RTL8139 lo fa su CR.BUFE.
- **ICR**: leggerlo restituisce le cause pendenti e le azzera. Il driver lo legge una volta dopo il reset.

#### Anelli di descrittori - manuale 3.2, 3.3, 14.4 e 14.5

Al posto del buffer circolare unico dell'RTL8139, l'82540EM usa due anelli di descrittori da 16 byte in RAM, uno per la ricezione e uno per la trasmissione. Ogni descrittore contiene l'indirizzo fisico di un buffer, la lunghezza e lo stato.

Ogni anello ha due indici:
- la **testa** (RDH, TDH) la muove la scheda: è il prossimo descrittore che userà;
- la **coda** (RDT, TDT) la muove il driver: la scheda lavora dalla testa fino alla coda esclusa. Testa uguale a coda vuol dire che non c'è niente da fare.

Regole del manuale (14.4, 14.5, 13.4.27):
- la base dell'anello va allineata a 16 byte, da cui `__attribute__((aligned(16)))` in `e1000_dev_t`;
- RDLEN e TDLEN sono in byte e devono essere multipli di 128, cioè di 8 descrittori: il driver ne usa 32 in RX e 8 in TX.

Gli anelli sono `volatile` perché li scrive anche la scheda via DMA. Senza, con `O3` il compilatore potrebbe leggere DD una volta sola e restare nel ciclo per sempre.

**Ricezione.** All'inizio RDH = 0 e RDT = 31: la scheda può riempire 31 descrittori, perché uno resta sempre fuori per distinguere anello pieno e anello vuoto. Quando arriva un frame la scheda lo scrive nel buffer del descrittore in testa, poi scrive lunghezza e stato con DD = 1. `recv_e1000()` guarda il descrittore `cur_rx`:
- con DD = 0 non è arrivato niente e restituisce 0;
- con DD = 1 copia il frame, azzera lo stato e scrive RDT = quel descrittore, cioè lo restituisce alla scheda.

**Trasmissione.** All'inizio TDH = TDT = 0 e tutti i descrittori hanno DD = 1, cioè sono liberi. `send_e1000()`:
1. aspetta DD = 1 su `cur_tx`, cioè che la scheda abbia finito con il frame precedente di quel descrittore;
2. copia il frame in `tx_buffer[cur_tx]`, scrive lunghezza e CMD (EOP + IFCS + RS) e azzera lo stato;
3. sposta TDT avanti di uno: la scheda invia e, grazie a RS, a fine invio rimette DD = 1.

#### Descrittore di ricezione - manuale 3.2.3

| Byte | Campo | Significato |
|---|---|---|
| 0-7 | Buffer Address | indirizzo fisico del buffer (`rx_buffer[i]`) |
| 8-9 | Length | byte scritti nel buffer, senza CRC perché SECRC = 1 |
| 10-11 | Packet Checksum | checksum calcolato dalla scheda, non usato |
| 12 | Status | bit 0 DD: descrittore usato; bit 1 EOP: ultimo pezzo del frame (tabella 3-2) |
| 13 | Errors | diverso da 0: frame con errori, il driver lo scarta |
| 14-15 | Special | informazioni VLAN, non usate |

Con buffer da 2048 byte un frame Ethernet sta sempre in un solo descrittore, quindi EOP vale sempre 1. Se capitasse il contrario, il driver scarta il frame.

#### Descrittore di trasmissione (formato legacy) - manuale 3.3.3

| Byte | Campo | Significato |
|---|---|---|
| 0-7 | Buffer Address | indirizzo fisico del buffer (`tx_buffer[i]`) |
| 8-9 | Length | byte da inviare |
| 10 | CSO | dove scrivere il checksum TCP/UDP, non usato |
| 11 | CMD | comandi (tabella 3-10) |
| 12 | STA | bit 0-3 stato (tabella 3-11), bit 4-7 riservati |
| 13 | CSS | da dove calcolare il checksum, non usato |
| 14-15 | Special | informazioni VLAN, non usate |

Bit di CMD usati: 0 EOP (ultimo pezzo del frame), 1 IFCS (la scheda aggiunge il CRC), 3 RS (a fine invio la scheda scrive DD nello stato). Il bit 5, DEXT, resta a 0: è quello che sceglie il formato legacy. Nello stato il driver guarda solo il bit 0, DD.

#### RCTL - Receive Control (0x0100) - manuale 13.4.22 e 14.4

| Bit | Nome | Significato | Nel driver |
|---|---|---|---|
| 26 | SECRC | 1 = la scheda toglie il CRC prima di scrivere il frame in RAM | 1 |
| 25 | BSEX | moltiplica per 16 le misure di BSIZE, per buffer oltre i 2048 byte | 0 |
| 17-16 | BSIZE | misura dei buffer RX con BSEX = 0: 00 = 2048, 01 = 1024, 10 = 512, 11 = 256 byte | 00 |
| 15 | BAM | accetta i broadcast | 1 |
| 13-12 | MO | quali bit dell'indirizzo usare per l'hash dei multicast (MTA) | 00 |
| 9-8 | RDMTS | soglia di descrittori liberi che fa scattare l'interrupt RXDMT0 | 00 |
| 7-6 | LBM | loopback: 00 = normale | 00 |
| 5 | LPE | accetta frame più lunghi di quelli standard (jumbo) | 0 |
| 4 | MPE | accetta tutti i multicast | 0 |
| 3 | UPE | accetta tutti gli unicast (promiscuo) | 0 |
| 2 | SBP | tiene anche i frame con errori | 0 |
| 1 | EN | ricezione accesa | 1, in `power_on_e1000()` |

Valore: `0x04008000` in `init_rx_buffer_e1000()`, poi `0x04008002` con EN.
- **Filtri**: bastano il nostro MAC in RAL0/RAH0 e BAM, perché le richieste ARP sono broadcast. A differenza dell'RTL8139 (RCR = `0x9F`) la scheda non è in modalità promiscua.
- **SECRC**: sull'RTL8139 la lunghezza comprende i 4 byte di CRC, qui no.
- Il manuale (14.4) consiglia di accendere EN solo dopo aver preparato l'anello: per questo EN arriva in `power_on_e1000()`.
- **In QEMU** ogni scrittura su RCTL blocca la ricezione per 1 secondo (`flush_queue_timer` in `hw/net/e1000.c`). I frame che arrivano in quel secondo restano in coda e vengono consegnati dopo, quindi non si perdono. Se il primo pacchetto parte meno di un secondo dopo l'accensione, la risposta arriva in ritardo: `arp_resolve()` aspetta 1 secondo (`ARP_TIMEOUT_TICKS`) e poi rimanda la richiesta, così nel pcap si vedono due richieste ARP. Su hardware vero non succede.

#### TCTL - Transmit Control (0x0400) - manuale 13.4.33 e 14.5

| Bit | Nome | Significato | Nel driver |
|---|---|---|---|
| 21-12 | COLD | distanza di collisione: 40h in full duplex, 200h in half duplex a 1 Gbps | 40h |
| 11-4 | CT | tentativi dopo una collisione, conta solo in half duplex | 0Fh |
| 3 | PSP | allunga i frame corti a 64 byte | 1 |
| 1 | EN | trasmissione accesa | 1, in `power_on_e1000()` |

Valore: `0x000400F8` in `init_tx_buffer_e1000()`, poi `0x000400FA` con EN.
- **CT**: la 13.4.33 consiglia 0Fh, la 14.5 cita 10h come standard Ethernet. In full duplex non conta.
- **PSP**: il padding dei frame corti lo fa la scheda, mentre sull'RTL8139 va fatto a mano. Il modello di QEMU non lo applica: nel pcap le richieste ARP escono da 42 byte, e slirp le accetta lo stesso.

#### TIPG - Transmit IPG (0x0410) - manuale 13.4.34 e 14.5

| Bit | Nome | Significato |
|---|---|---|
| 29-20 | IPGR2 | durata totale della pausa prima di un frame non consecutivo |
| 19-10 | IPGR1 | prima parte di quella pausa: se in quel tempo c'è attività sul cavo, il conteggio riparte |
| 9-0 | IPGT | pausa fra due frame inviati uno dopo l'altro |

Valore `0x00A0280A`: IPGT = 10, IPGR1 = 10, IPGR2 = 10, dalla tabella in 14.5 per il rame (chip diversi dall'82544GC/EI). La 13.4.34 indica 8 e 6 per IPGR1 e IPGR2. Entrambi contano solo in half duplex, e il manuale consiglia di scriverli comunque.

#### RAL0, RAH0 e MTA (0x5400, 0x5404, 0x5200) - manuale 13.5.1-3, 5.6.1 e 14.4

- La scheda copia il MAC dalla EEPROM (parole 0-2) in RAL0/RAH0 (5.6.1). `insert_mac_addr_in_struct_e1000()` lo legge in `init_e1000()`: byte 0-3 da RAL0, byte 4-5 dai 16 bit bassi di RAH0.
- **AV** (bit 31 di RAH0): 1 = la scheda accetta i frame per questo indirizzo. `init_rx_buffer_e1000()` riscrive RAL0 e poi RAH0 con AV = 1. Il manuale (13.5.3) chiede di scrivere prima la parte bassa e poi quella alta.
- **MTA**: 128 registri da 32 bit, un bit per ogni valore dell'hash dei multicast. Il manuale (14.4) li fa azzerare: nessun multicast accettato.

#### Differenze con l'RTL8139

| | RTL8139 | 82540EM |
|---|---|---|
| Registri | porte I/O (`inb`, `outl`) | MMIO a 32 bit |
| Ricezione | un ring da 8K, ogni pacchetto con un header da 4 byte | 32 descrittori, un buffer da 2048 byte ciascuno |
| Trasmissione | 4 descrittori fissi (TSAD, TSD) | anello di 8 descrittori, si invia spostando TDT |
| Fine lavoro | bit OWN in TSD, BUFE in CR | bit DD nel descrittore |
| CRC in ricezione | compreso nella lunghezza | tolto dalla scheda (SECRC) |
| Frame corti | padding a mano | PSP |
| MAC | IDR0-5 | RAL0, RAH0 |

#### Prova in QEMU

Solo la e1000:

```
-netdev user,id=n1 -device e1000,netdev=n1
```

Le due schede insieme, su due reti diverse:

```
-netdev user,id=n1 -device rtl8139,netdev=n1
-netdev user,id=n2,net=10.0.3.0/24 -device e1000,netdev=n2
```

Con la seconda configurazione `ifconfig` mostra le due schede, ognuna con il suo driver.
