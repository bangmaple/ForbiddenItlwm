//
//  timeout.cpp
//  AppleIntelWifiAdapter
//
//  Created by 钟先耀 on 2020/1/30.
//  Copyright © 2020 钟先耀. All rights reserved.
//

/*
 * Copyright (C) 2020  钟先耀
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#ifndef timeout_cpp
#define timeout_cpp

#include <sys/timeout.h>
#include <IOKit/IOCommandGate.h>

extern IOWorkLoop *_fWorkloop;
extern IOCommandGate *_fCommandGate;

int splnet()
{
    return 1;
}

void splx(int s)
{
}

void timeout_set(CTimeout **t, void (*fn)(void *), void *arg)
{
    _fCommandGate->runAction(&CTimeout::timeout_set, t, (void*)fn, arg);
}

int timeout_add_msec(CTimeout **to, int msecs)
{
    return _fCommandGate->runAction(&CTimeout::timeout_add_msec, to, _fWorkloop, &msecs) == kIOReturnSuccess ? 1 : 0;
}

int timeout_add_sec(CTimeout **to, int secs)
{
    return timeout_add_msec(to, secs * 1000);
}

int timeout_add_usec(CTimeout **to, int usecs)
{
    return timeout_add_msec(to, (int) usecs / 1000);
}

/*
 * wifiperf5n: run fn(arg) on the driver's main work loop gate, where the RX interrupt source and every CTimeout callback
 * already run. Block Ack teardown is called from task threads (iwx_ba_task, newstate), which are not gated; freeing
 * ba_buf there raced the RX path, which then armed ba_gap_to on a freed buffer (12-17 19:24 NULL deref in
 * ieee80211_input_ba_gap_timeout). Already in the gate (RX path, timers) -> direct call.
 */
static IOReturn ieee80211_gated_tramp(OSObject *, void *a0, void *a1, void *, void *)
{
    ((void (*)(void *))a0)(a1);
    return kIOReturnSuccess;
}

void ieee80211_gated(void (*fn)(void *), void *arg)
{
    if (_fWorkloop == NULL || _fCommandGate == NULL || _fWorkloop->inGate()) {
        fn(arg);
        return;
    }
    _fCommandGate->runAction(ieee80211_gated_tramp, (void *)fn, arg);
}

int timeout_del(CTimeout **to)
{
    //    IOLog("timeout_del\n");
    return _fCommandGate->runAction(&CTimeout::timeout_del, to, _fWorkloop) == kIOReturnSuccess ? 1 : 0;
}

int timeout_free(CTimeout **to)
{
    return _fCommandGate->runAction(&CTimeout::timeout_free, to, _fWorkloop) == kIOReturnSuccess ? 1 : 0;
}

int timeout_pending(CTimeout **to)
{
    return _fCommandGate->runAction(&CTimeout::timeout_pending, to) == kIOReturnSuccess ? 1 : 0;
}

int timeout_initialized(CTimeout **to)
{
    return (*to) != NULL;
}

#endif /* timeout_cpp */
