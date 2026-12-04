#include "config.h"

#include "utilities/enigma/enigma.h"
#include "utilities/stdlib/stdlib.h"
#include "utilities/string/string.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("modulo per la crittografia di caratteri seguendo la logica della macchina enigma");


const uchar plugboard[LENPLUGBOARD][2] = {
    {'A', 'Z'}, {'Z', 'A'},
    {'B', 'Y'}, {'Y', 'B'},
    {'C', 'X'}, {'X', 'C'},
    {'D', 'W'}, {'W', 'D'},
    {'E', 'V'}, {'V', 'E'},
    {'F', 'U'}, {'U', 'F'},
    {'G', 'T'}, {'T', 'G'},
    {'H', 'S'}, {'S', 'H'},
    {'I', 'R'}, {'R', 'I'},
    {'J', 'Q'}, {'Q', 'J'}
};


/*
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ\0"    // alfabeto standard
    "JEKMFLGDQVZNTOWYHXUSPAIBRC\0",   // rotore 1
    "AJDKSIRUXBLHWTMCQGZNPYFVOE\0",   // rotore 2
    "BDFHJLCPRTXVZNYEIWGAKMUSQO\0"    // rotore 3
*/
uchar alfabeto[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";

// questi contatori consentono di capire quando il riflettore num. 2 e num. 3 devono girare 
// (a ogni giro completo del primo, gira il secondo, etc..)

u8 
    count_rotore1 = 0, 
    count_rotore2 = 0;


uchar *rotore1 = (uchar*) "EKMFLGDQVZNTOWYHXUSPAIBRCJ";
uchar *rotore2 = (uchar*) "AJDKSIRUXBLHWTMCQGZNPYFVOE";
uchar *rotore3 = (uchar*) "BDFHJLCPRTXVZNYEIWGAKMUSQO";

uchar riflettore[LENRIFLETTORE][2] = {
    {'A', 'Y'}, {'Y', 'A'},
    {'B', 'R'}, {'R', 'B'},
    {'C', 'U'}, {'U', 'C'},
    {'D', 'H'}, {'H', 'D'},
    {'E', 'Q'}, {'Q', 'E'},
    {'F', 'S'}, {'S', 'F'},
    {'G', 'L'}, {'L', 'G'},
    {'I', 'P'}, {'P', 'I'},
    {'J', 'X'}, {'X', 'J'},
    {'K', 'N'}, {'N', 'K'},
    {'M', 'O'}, {'O', 'M'},
    {'T', 'Z'}, {'Z', 'T'},
    {'V', 'W'}, {'W', 'V'},
};


uchar container; // contenitore carattere premuto da tastiera 


O3 ainline const uchar m_plugboard(const uchar c)
{
    /*
        FASE Plugboard:
        In questa fase, vengono convertiti 10 caratteri da una 'mappa' prestabilita.
        Quella che ho preso io è:

            'A' : 'Z', 'Z' : 'A',   # 'A' == 'Z' <--> 'Z' == 'A'
            'B' : 'Y', 'Y' : 'B',   # 'B' == 'Y' <--> 'Y' == 'B'
            'C' : 'X', 'X' : 'C',   # 'C' == 'X' <--> 'X' == 'C'
            'D' : 'W', 'W' : 'D',   # 'D' == 'W' <--> 'W' == 'D'
            'E' : 'V', 'V' : 'E',   # 'E' == 'V' <--> 'V' == 'E'
            'F' : 'U', 'U' : 'F',   # 'F' == 'U' <--> 'U' == 'F'
            'G' : 'T', 'T' : 'G',   # 'G' == 'T' <--> 'T' == 'G'
            'H' : 'S', 'S' : 'H',   # 'H' == 'S' <--> 'S' == 'H'
            'I' : 'R', 'R' : 'I',   # 'I' == 'R' <--> 'R' == 'i'
            'J' : 'Q', 'Q' : 'J'    # 'J' == 'Q' <--> 'Q' == 'J'

        Se nel testo da criptare compare un carattere di quelli mappati in questa tabella, verra' sostituito col suo equivalente

        testo input:
        CIAO
        testo output:
        XRZO

        perche':
        'C' == 'X'
        'I' == 'R'
        'A' == 'Z'
        La 'O' rimane invariata perche' non e' mappata nella tabella.
    */

    for (size_t i = 0; i < LENPLUGBOARD; i++)
        if (c == plugboard[i][0])
            return plugboard[i][1];
 
        else if (c == plugboard[i][1])
            return plugboard[i][0];

    // caso in cui il carattere non e' mappato, restituisco il carattere c normale
    return c; 
}


O3 ainline const uchar m_riflettore(const uchar c)
{
    // stesso concetto della plugboaqrd
    for (size_t i = 0; i < 26; i++)
        if (c == riflettore[i][0]) 
            return riflettore[i][1];
 
        else if (c == riflettore[i][1])
            return riflettore[i][0];

    return c;
}


O3 ainline uchar* gira_rotore(uchar *rotore)
{
    // @*rotore: mantiene l'indirizzo dell'inizio dell'array
    
    uchar *tmp_mem_rotore = rotore;
    char last = tmp_mem_rotore[LENROTORE - 1];
    
    for (size_t i = LENROTORE - 1; i > 0; i--)
        tmp_mem_rotore[i] = tmp_mem_rotore[i - 1];
    
    tmp_mem_rotore[0] = last;
    return rotore; 
}


O3 ainline uchar rotore_reverse(uchar *rotor, uchar c)
{
    for (u8 i = 0; i < 26; i++)
        if (rotor[i] == c)
            return 'A' + i;

    // metti caso che sono sfigato, non si sa mai
    return c; 
}


O3 ainline void update_stato_rotori()
{
    rotore1 = gira_rotore(rotore1);
    count_rotore1++;

    if (GIRO_COMPLETO(count_rotore1)) {
        // il primo rotore ha completato un giro,
        // quindi deve tornare a 1 e gira di 1
        // il secondo rotore
        count_rotore1 = 1;
        count_rotore2++;
        rotore2 = gira_rotore(rotore2);
    
        if (GIRO_COMPLETO(count_rotore2)) {
            // il secondo rotore ha completato un giro,
            // quindi deve tornare a 1 e gira di 1
            // il terzo rotore
            count_rotore2 = 1;
            rotore3 = gira_rotore(rotore3);
        }
    }
}


O3 uchar core_enigma(uchar container)
{
    if (!container || container > 'Z' || container < 'A')
        return 0;

    container = m_plugboard(container);

    // INIZIO FASE ROTORI
    container = rotore1[(u8) container - (u8) 'A'];
    update_stato_rotori();

    // passaggio al secondo rotore
    container = rotore2[(u8) container - (u8) 'A'];

    // passaggio al terzo rotore
    container = rotore3[(u8) container - (u8) 'A'];

    // INIZIO FASE RIFLETTORE 
    container = m_riflettore(container);

    // INIZIO FASE ROTORI REVERSE   
    container = rotore_reverse(rotore3, container);
    container = rotore_reverse(rotore2, container);
    container = rotore_reverse(rotore1, container);

    // INIZIO FASE PLUGBOARD 
    container = m_plugboard(container);

    return container;
}
