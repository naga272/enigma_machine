#include "utilities/memory/heap/malloc.h"
#include "utilities/string/string.h"
#include "utilities/dict/dict.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION(
    "creazione, gestione e eliminazione dei dict"
);


/*
* Libreria standard per la gestione dei dict con tipi indefiniti
*
* Struttura:
* dict_get(d, &ip)
*    +---- dict_find(d, &ip)
*           +---- hash(&ip, size)               -> slot di partenza
*           +---- equals(&ip, slot->key, size)  -> e' la chiave cercata?
*
* Dallo slot di partenza si va avanti uno slot alla volta:
*   FREE -> la chiave non c'e'
*   LOCK -> se equals restituisce 1 e' lei, altrimenti slot successivo
*   DEL  -> slot successivo
*/


// per un nuovo tipo di chiave basta aggiungere un descrittore qui
// una struct deve essere packed: hash e equals leggono anche il padding
const dict_key_type_t DICT_KEY_U32 = {
    sizeof(u32),
    dict_fast_hash,
    dict_equals
};


const dict_key_type_t DICT_KEY_STR = {
    sizeof(char*),
    dict_hash_str,
    dict_equals_str
};


const dict_key_type_t DICT_KEY_IP = {
    sizeof(u32),
    dict_fast_hash,
    dict_equals
};



O3 u32 dict_fast_hash(const void* key, u32 size)
{
    /*
    * fnv-1a a 32 bit:
    *   https://en.wikipedia.org/wiki/Fowler%E2%80%93Noll%E2%80%93Vo_hash_function#FNV_hash_parameters
    *   offset basis: 2166136261
    *   prime:        16777619 = 2^24 + 2^8 + 0x93
    */
    const u8* p = key;
    u32 h = 2166136261u;

    while (size--)
        h = (h ^ *p++) * 16777619u;

    /*
    * Fase hash moltiplicativo di Knuth
    * i bit bassi di fnv-1a dipendono solo dai bit bassi di ogni byte:
    * gli indirizzi della kmalloc finiscono con 000, quindi andrebbero
    * quasi tutti nello stesso slot
    */
    h ^= h >> 16;
    h *= 2654435761u;

    return h ^ (h >> 16);
}


O3 u32 dict_hash_str(const void* key, u32 size)
{
    // la chiave e' un char*: l'hash va fatto sulla stringa, non sul puntatore
    const char* s = *(char* const*) key;

    return dict_fast_hash(s, strlen(s));
}


O3 i32 dict_equals(const void* a, const void* b, u32 size)
{
    return memcmp((void*) a, (void*) b, size) == 0;
}


O3 i32 dict_equals_str(const void* a, const void* b, u32 size)
{
    const char* str1 = *(char* const*) a;
    const char* str2 = *(char* const*) b;

    // strcmp del kernel: 1 se uguali, 0 se diverse
    return strcmp((const uchar*) str1, (const uchar*) str2);
}


O3 i32 dict_find(dict_t* d, const void* key)
{
    // restituisce l'indice dello slot con la chiave, -1 se manca
    if (d == NULL)
        return -1;

    const dict_key_type_t* type = d->key_type;
    u32 mask = d->cap - 1;
    u32 idx = type->hash(key, type->size) & mask;

    for (u32 n = 0; n < d->cap; n++, idx = (idx + 1) & mask) {
        dict_slot_t* slot = &d->slots[idx];

        if (slot->status == DICT_STATUS_FREE)
            return -1;

        if (slot->status == DICT_STATUS_LOCK && type->equals(key, slot->key, type->size))
            return idx;
    }

    return -1;
}


O3 ainline u32 dict_find_room(dict_t* d, const void* key)
{
    // primo slot FREE o DEL per una chiave che non c'e' ancora
    // esiste sempre: dict_set non supera mai il 75% degli slot
    u32 mask = d->cap - 1;
    u32 idx = d->key_type->hash(key, d->key_type->size) & mask;

    while (d->slots[idx].status == DICT_STATUS_LOCK)
        idx = (idx + 1) & mask;

    return idx;
}


O3 ainline i32 dict_rehash(dict_t* d)
{
    // sposta le chiavi in un array nuovo, gli slot DEL spariscono
    dict_slot_t* old_slots = d->slots;
    u32 old_cap = d->cap;
    u32 new_cap = old_cap;

    // raddoppia solo se le chiavi sono tante, altrimenti basta togliere i DEL
    if ((d->used + 1) * 2 > old_cap)
        new_cap = old_cap * 2;

    dict_slot_t* new_slots = kcalloc(sizeof(dict_slot_t) * new_cap);
    if (new_slots == NULL)
        return -ENOMEM;

    d->slots = new_slots;
    d->cap = new_cap;
    d->deleted = 0;

    for (u32 i = 0; i < old_cap; i++)
        if (old_slots[i].status == DICT_STATUS_LOCK)
            d->slots[dict_find_room(d, old_slots[i].key)] = old_slots[i];

    kfree(old_slots);
    return 0;
}


i32 dict_has(dict_t* d, const void* key)
{
    return dict_find(d, key) >= 0;
}


i32 dict_del(dict_t* d, const void* key)
{
    i32 idx = dict_find(d, key);
    if (idx < 0)
        return -ENOENT;

    d->slots[idx].status = DICT_STATUS_DEL;
    d->used--;
    d->deleted++;

    return 0;
}


void* dict_get(dict_t* d, const void* key)
{
    i32 idx = dict_find(d, key);
    if (idx < 0)
        return NULL;

    return d->slots[idx].val;
}


i32 dict_set(dict_t* d, const void* key, const void* val)
{
    if (d == NULL)
        return -EINVARG;

    i32 idx = dict_find(d, key);
    if (idx >= 0) {
        memcpy(d->slots[idx].val, (void*) val, d->val_size);
        return 0;
    }

    // copia prima di dict_rehash: val potrebbe puntare dentro questo dict
    dict_slot_t slot = { .status = DICT_STATUS_LOCK };

    memcpy(slot.key, (void*) key, d->key_type->size);
    memcpy(slot.val, (void*) val, d->val_size);

    if ((d->used + d->deleted + 1) * 4 > d->cap * 3) {
        i32 res = dict_rehash(d);
        if (res < 0)
            return res;
    }

    idx = dict_find_room(d, slot.key);
    if (d->slots[idx].status == DICT_STATUS_DEL)
        d->deleted--;

    d->slots[idx] = slot;
    d->used++;

    return 0;
}


i32 dict_next(dict_t* d, u32* it, void** key, void** val)
{
    if (d == NULL)
        return 0;

    while (*it < d->cap) {
        dict_slot_t* slot = &d->slots[(*it)++];

        if (slot->status != DICT_STATUS_LOCK)
            continue;

        *key = slot->key;
        *val = slot->val;
        return 1;
    }

    return 0;
}


void dict_destroy(dict_t* d)
{
    if (d == NULL)
        return;

    kfree(d->slots);
    kfree(d);
}


dict_t* dict_create(const dict_key_type_t* key_type, u32 val_size)
{
    if (key_type->size > DICT_KEY_MAX || val_size > DICT_VAL_MAX)
        return NULL;

    dict_t* d = kcalloc(sizeof(dict_t));
    if (d == NULL)
        return NULL;

    d->slots = kcalloc(sizeof(dict_slot_t) * DICT_CAP_INIT);
    if (d->slots == NULL) {
        kfree(d);
        return NULL;
    }

    d->key_type = key_type;
    d->val_size = val_size;
    d->cap = DICT_CAP_INIT;

    return d;
}
