#ifndef ENIGMA_H
#define ENIGMA_H

#include <stddef.h>
#include "config.h"


#define LENROTORE 26
#define LENPLUGBOARD 20
#define LENRIFLETTORE 26
#define GIRO_COMPLETO(rotore) (rotore == LENROTORE)


extern uchar core_enigma(uchar container);


#endif