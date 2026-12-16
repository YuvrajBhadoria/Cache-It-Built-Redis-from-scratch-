// stdlib
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
// system
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/ip.h>
// C++
#include <vector>
#include <string>
#include <map>


struct HNode{
    HNode *next = NULL;
    uint64_t hcode = 0; // hash value
};

struct HTab{
    HNode **tab = NULL;
    size_t mask = 0;
    size_t size =0;
};

static void h_init(HTab *htab, size_t n){
    assert(n > 0 && ((n-1) & n) == 0);
    htab->tab = (HNode **)calloc(n,sizeof(HNode *));
    htab->mask = n-1;
    htab->size = 0;
}

static void h_insert(HTab *htab , HNode *node){
    size_t pos = node->hcode & htab->mask;
    HNode *next = htab->tab[pos];
    node->next = next;
    htab->tab[pos] = node;
    htab->size++;
}

static HNode **h_lookup(HTab *htab, HNode *key, bool (*eq)(HNode *, HNode*)){
    if(!htab->tab){
        return NULL;
    }
    size_t pos = key->hcode & htab->mask ;
    HNode **from = &htab->tab[pos];
    for(HNode *cur; (cur = *from) != NULL; from = &cur->next){
        if(cur->hcode == key->hcode && eq(cur,key)){
            return from;
        }
    }

    return NULL;
}

static HNode *h_detach(HTab *htab, HNode **from){
    HNode *node = *from;
    *from = node->next;
    htab->size--;
    return node;
}