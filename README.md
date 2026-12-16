# EnigmaOS

![Language](https://img.shields.io/badge/Language-C-black?style=flat) 
![Language](https://img.shields.io/badge/Language-asm-brown?style=flat)
![Language](https://img.shields.io/badge/Language-ld-white?style=flat)
![Language](https://img.shields.io/badge/Language-bash-green?style=flat) 
![Language](https://img.shields.io/badge/Language-python-yellow?style=flat) 
![Testing](https://img.shields.io/badge/Test-Pass-true)

**EnigmaOS** è un sistema operativo a 32 bit minimale scritto in Assembly e C, progettato per emulare il comportamento della storica macchina crittografica Enigma utilizzata durante la Seconda Guerra Mondiale.

## Contesto Storico

La macchina **Enigma** fu utilizzata dalle forze armate tedesche per cifrare messaggi sensibili. Era considerata inizialmente "invincibile" dal punto di vista crittografico, ma venne infine decifrata grazie al lavoro di matematici polacchi e britannici.

Questo sistema operativo è un omaggio all'enigma della seconda guerra mondiale, simulando la logica interna della macchina Enigma direttamente a basso livello, senza dipendere da sistemi operativi esterni.


## Funzionalità Principali

- Emulazione della **plugboard**, dei **rotori** e del **riflettore** (vedi file in `src/utilities/enigma/enigma.c` e `src/utilities/enigma/enigma.h`).
- Input utente tramite interfaccia a linea di comando testuale.
- Algoritmo di cifratura fedele alla logica Enigma.
- Interfaccia interattiva minimale.
- Stack di rete scritto da zero: driver per le schede rtl8139 ed e1000, ARP, IPv4 con tabella di routing e ICMP (ping).

## Funzionalità aggiuntive

Ho aggiunto dei comandi base:
- `QUIT`: spegne la macchina
- `REBOOT`: riavvia la macchina
- `CLS`: pulisce la CLI
- `IFCONFIG`: mostra informazioni riguardo le schede di rete presenti
- `PING a.b.c.d`: controlla se un host è raggiungibile
- `ARPTABLE`: mostra la cache ARP
- `GPUINFO`: mostra informazioni sulle GPU presenti

## Rete

EnigmaOS trova le schede di rete sul bus PCI, le gestisce con un'interfaccia comune ai driver e comunica con altri host tramite ARP, IPv4 e ICMP.

| Livello   | Implementato    |
|-----------|-----------------|
| Internet  | IPv4, ICMP      |
| Data link | ARP, RARP, driver rtl8139 ed e1000 |

L'obiettivo è far comunicare due macchine EnigmaOS scambiando messaggi cifrati. UDP e TCP sono ancora da implementare.

La spiegazione completa, dalla scansione PCI al ping, è nella [documentazione della rete](src/utilities/net/README.md).

## Requisiti

- [x] **Cross C compiler**
- [x] **NASM** assembler 
- [x] **Make** 
- [x] **QEMU**
- [ ] Macchina Linux


## Come Compilare ed Eseguire

```bash
# rende eseguibile build.sh e compila
chmod +x ./build.sh && ./build.sh
# esegue qemu
make run
```

## Dimostrazione pratica

video dimostrazione: https://youtu.be/-Zd_L_AzzGo

## Fonti

- Wikipedia: https://en.wikipedia.org/wiki/Enigma_machine
- OsDev: https://wiki.osdev.org/Expanded_Main_Page
- Chromium: https://www.chromium.org/chromium-os/developer-library/reference/linux-constants/syscalls/#x86-32-bit
- Kernel source code Linux: https://github.com/torvalds/linux/
- szhou42: https://github.com/szhou42/osdev

