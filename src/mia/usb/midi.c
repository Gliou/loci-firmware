/*
 * Créé le 2026-12-07 by GliouCNR©70
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/* Claviers USB-MIDI branchés sur la LOCI (pilote usb_midi_host).
 * On retient quels appareils sont montés ; acia.c fait passer les octets.
 */

#include "tusb.h"
#include "usb_midi_host.h"
#include "usb/usb.h"
#include "usb/midi.h"

// Bit n = appareil n+1 monté en MIDI
static uint32_t midi_mounted;
static uint8_t midi_cables_tx[CFG_TUH_DEVICE_MAX];

void tuh_midi_mount_cb(uint8_t dev_addr, uint8_t in_ep, uint8_t out_ep,
                       uint8_t num_cables_rx, uint16_t num_cables_tx)
{
    (void)in_ep;
    (void)out_ep;
    if (dev_addr == 0 || dev_addr > CFG_TUH_DEVICE_MAX)
        return;
    midi_mounted |= 1u << (dev_addr - 1);
    midi_cables_tx[dev_addr - 1] = (uint8_t)num_cables_tx;
    usb_set_status(dev_addr, "MIDI %d in %d out", num_cables_rx, num_cables_tx);
    printf("MIDI %d mounted\n", dev_addr);
}

// Le pilote l'appelle pour chaque appareil débranché, MIDI ou non.
void tuh_midi_umount_cb(uint8_t dev_addr, uint8_t instance)
{
    (void)instance;
    if (dev_addr == 0 || dev_addr > CFG_TUH_DEVICE_MAX)
        return;
    if (midi_mounted & (1u << (dev_addr - 1)))
        printf("MIDI %d unmounted\n", dev_addr);
    midi_mounted &= ~(1u << (dev_addr - 1));
    midi_cables_tx[dev_addr - 1] = 0;
}

uint8_t midi_get_dev(void)
{
    for (uint8_t i = 0; i < CFG_TUH_DEVICE_MAX; i++)
        if (midi_mounted & (1u << i))
            return i + 1;
    return 0;
}

bool midi_is_mounted(uint8_t dev_addr)
{
    if (dev_addr == 0 || dev_addr > CFG_TUH_DEVICE_MAX)
        return false;
    return !!(midi_mounted & (1u << (dev_addr - 1)));
}

uint8_t midi_tx_cables(uint8_t dev_addr)
{
    if (!midi_is_mounted(dev_addr))
        return 0;
    return midi_cables_tx[dev_addr - 1];
}
