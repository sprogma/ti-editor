#include "network_impl.h"
#include "requests.h"

#include <ds.h>
#include <mp.h>
#include <api.h>
#include <bestassert.h>
#include <scheduler.h>

struct NetworkContext network_ctx;
#define ctx network_ctx

NetworkNode network_get_self() {
    return ctx.self_id;
}

u64 network_list(NetworkNode *nodes, u64 max_count) {
    rwl_read(&ctx.peers_lock);
    for (u64 i = 0; i < max_count && i < hmlen(ctx.peers); ++i) {
        nodes[i] = ctx.peers[i].key;
    }
    rwl_unread(&ctx.peers_lock);
    return hmlen(ctx.peers);
}


bool send_to_peer(Peer *peer, const byte *req, u64 req_size, bool use_control_stream) {
    if (use_control_stream) {
        Channel *control = get_control_channel(peer);
        if (control == NULL) {
            return false;
        }
        return channel_send(control, req, req_size, false) == 0;
    } else {
        Channel *tmp_ch = open_channel(peer, true);
        if (tmp_ch == NULL) {
            return false;
        }
        return channel_send(tmp_ch, req, req_size, true) == 0;
    }
}

void send_to_node(NetworkNode node, const byte *req, u64 req_size, bool use_control_stream) {
    // find route to node
    Peer **peers = NULL;
    rwl_read(&ctx.peers_lock);
    i64 count = hmlen(ctx.peers);
    arrsetcap(peers, count);
    for (i64 i = 0; i < count; ++i) {
        Peer *p = ctx.peers[i].value;
        if (ref_peer(p)) {
            arrput(peers, p);
        }
    }
    rwl_unread(&ctx.peers_lock);

    count = arrlen(peers);
    if (count == 0) {
        printf("send_to_node failed: no peers\n");
        return;
    }

    i64 found = -1;
    for (i64 i = 0; i < count; ++i) {
        if (peers[i]->id == node) {
            found = i;
        }
    }

    if (found != -1) {
        send_to_peer(peers[found], req, req_size, use_control_stream);
    } else {
        i64 send_to = min(max(3, count / 3), count);
        i64 sent = 0;
        for (i64 i = 0; i < send_to; ++i) {
            sent += send_to_peer(peers[i], req, req_size, use_control_stream);
        }
        if (sent == 0) {
            // TODO: fallback
            printf("send_to_node failed: peers send failed\n");
            panic();
        }
    }

    for (i64 i = 0; i < count; ++i) {
        unref_peer(peers[i]);
    }
    arrfree(peers);
}

