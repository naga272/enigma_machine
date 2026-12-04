#ifndef DICT_H
#define DICT_H

#include "config.h"


/*
* Chiave e valore si passano per indirizzo e vengono copiati nello slot:
*
*   dict_t* d = dict_create(&DICT_KEY_U32, sizeof(arp_cache_entry_t));
*
*   dict_set(d, &ip, &entry);
*   arp_cache_entry_t* e = dict_get(d, &ip);
*/


// stato di uno slot. FREE deve valere 0: gli slot nascono azzerati da kcalloc
#define DICT_STATUS_FREE 0
#define DICT_STATUS_LOCK 1
#define DICT_STATUS_DEL  2

// byte massimi nello slot, multipli di 4 per tenere allineati i campi
#define DICT_KEY_MAX 8      // max size chiave
#define DICT_VAL_MAX 24     // max size del val

// numero di slot alla creazione, deve essere una potenza di 2
#define DICT_CAP_INIT 16


/*
* Regole per un tipo di chiave, i descrittori sono in dict.c
* @size: byte della chiave
* @hash: hash della chiave
* @equals: 1 se le due chiavi sono uguali, altrimenti 0
*/
typedef struct dict_key_type {
    u32 size;
    u32 (*hash)   (const void* key, u32 size);
    i32 (*equals) (const void* a, const void* b, u32 size);
} dict_key_type_t;


/*
* Ogni slot del dict:
* | status |   key              |        val         |
* | 8 byte | DICT_KEY_MAX bytes | DICT_VAL_MAX bytes |
*/
typedef struct dict_slot {
    u8 status;
    u8  key[DICT_KEY_MAX];
    u8  val[DICT_VAL_MAX];
} dict_slot_t;


/*
* @key_type: regole per la gestione della chiave
* @val_size: byte del valore
* @cap: numero di slot, sempre potenza di 2
* @used: quanti slot sono LOCK
* @deleted: quanti slot sono DEL
* @slots: array di cap slot
*/
typedef struct dictionary {
    const dict_key_type_t* key_type;
    u32 val_size;
    u32 cap;
    u32 used;
    u32 deleted;
    dict_slot_t* slots;
} dict_t;


extern const dict_key_type_t DICT_KEY_U32;
extern const dict_key_type_t DICT_KEY_MAC;
extern const dict_key_type_t DICT_KEY_STR;  // salva il char*, non la stringa
extern const dict_key_type_t DICT_KEY_IP;


u32 dict_fast_hash(const void* key, u32 size);
i32 dict_equals(const void* a, const void* b, u32 size);
u32 dict_hash_str(const void* key, u32 size);
i32 dict_equals_str(const void* a, const void* b, u32 size);

// NULL se manca memoria o se chiave / valore superano i byte massimi
dict_t* dict_create(const dict_key_type_t* key_type, u32 val_size);
void    dict_destroy(dict_t* d);

// il ptr restituito resta valido fino alla prossima dict_set
void*   dict_get(dict_t* d, const void* key);                   // NULL se manca
i32     dict_set(dict_t* d, const void* key, const void* val);  // inserisce o aggiorna
i32     dict_del(dict_t* d, const void* key);                   // -ENOENT se manca
i32     dict_has(dict_t* d, const void* key);                   // 1 / 0

i32     dict_next(dict_t* d, u32* it, void** key, void** val);


#endif
