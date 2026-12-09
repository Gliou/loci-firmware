/*
 * Créé le 2026-12-07 by GliouCNR©70
 * Modifié le 2026-12-07 by GliouCNR©70 : lit le nom du clavier (chaînes USB
 * fabricant et produit) pour que l'Oric l'affiche, comme Logic sur le Mac.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/* Claviers USB-MIDI branchés sur la LOCI (pilote usb_midi_host).
 * On retient quels appareils sont montés ; acia.c fait passer les octets.
 */

#include <string.h>
#include "pico/time.h"
#include "tusb.h"
#include "usb_midi_host.h"
#include "usb/usb.h"
#include "usb/midi.h"

// Bit n = appareil n+1 monté en MIDI
static uint32_t midi_mounted;
static uint8_t midi_cables_tx[CFG_TUH_DEVICE_MAX];

// Nom de chaque clavier, en majuscules (ex. "ARTURIA KEYSTEP 32")
static char midi_name[CFG_TUH_DEVICE_MAX][MIDI_NAME_MAX + 1];
static uint32_t midi_name_todo;  // Bit n = nom de l'appareil n+1 à lire
static uint8_t mn_dev;           // Appareil dont on lit le nom, 0 = aucun
static uint8_t mn_step;          // 0 = fabricant, 1 = produit, 2 = fini
static bool mn_wait;             // Demande envoyée, réponse attendue
static uint32_t mn_time;         // Début de l'étape (ms), pour abandonner
static uint8_t mn_buf[64] TU_ATTR_ALIGNED(4);  // Chaîne USB (UTF-16LE)

void tuh_midi_mount_cb(uint8_t dev_addr, uint8_t in_ep, uint8_t out_ep,
                       uint8_t num_cables_rx, uint16_t num_cables_tx)
{
    (void)in_ep;
    (void)out_ep;
    if (dev_addr == 0 || dev_addr > CFG_TUH_DEVICE_MAX)
        return;
    midi_mounted |= 1u << (dev_addr - 1);
    midi_cables_tx[dev_addr - 1] = (uint8_t)num_cables_tx;
    midi_name[dev_addr - 1][0] = 0;
    midi_name_todo |= 1u << (dev_addr - 1);   // Lu plus tard par midi_task()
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
    midi_name[dev_addr - 1][0] = 0;
    midi_name_todo &= ~(1u << (dev_addr - 1));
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

const char *midi_get_name(uint8_t dev_addr)
{
    if (!midi_is_mounted(dev_addr))
        return "";
    return midi_name[dev_addr - 1];
}

/* Lecture du nom (ajouté le 2026-12-07 by GliouCNR©70).
 * Le fabricant puis le produit, l'un après l'autre, hors des fonctions de
 * rappel du montage (le canal de contrôle USB peut y être occupé).
 */

// Ajoute la chaîne reçue au nom : "AKAI" + "LPK25 WIRELESS". Si le produit
// commence déjà par le fabricant ("ARTURIA KEYSTEP 32"), il le remplace.
static void midi_name_add(uint8_t dev_addr, uint16_t len)
{
    char tmp[MIDI_NAME_MAX + 1];
    uint8_t n = 0;
    uint16_t blen = mn_buf[0];
    if (blen > len)
        blen = len;
    for (uint16_t i = 2; i + 1 < blen && n < MIDI_NAME_MAX; i += 2) {
        uint16_t c = mn_buf[i] | (mn_buf[i + 1] << 8);
        if (c < 0x20 || c > 0x7E)
            c = ' ';                // Lettre accentuée, etc. : l'Oric n'a que l'ASCII
        if (c >= 'a' && c <= 'z')
            c -= 32;
        if (c == ' ' && (n == 0 || tmp[n - 1] == ' '))
            continue;               // Pas d'espace en tête ni d'espaces doublés
        tmp[n++] = (char)c;
    }
    while (n && tmp[n - 1] == ' ')
        n--;
    tmp[n] = 0;
    if (!n)
        return;
    char *nom = midi_name[dev_addr - 1];
    size_t l = strlen(nom);
    if (l == 0 || strncmp(tmp, nom, l) == 0) {
        strcpy(nom, tmp);
    } else if (l + 1 < MIDI_NAME_MAX) {
        nom[l] = ' ';
        strncpy(nom + l + 1, tmp, MIDI_NAME_MAX - l - 1);
        nom[MIDI_NAME_MAX] = 0;
    }
}

static void midi_name_cb(tuh_xfer_t *xfer)
{
    if (!mn_wait || xfer->daddr != mn_dev)
        return;
    if (xfer->result == XFER_RESULT_SUCCESS)
        midi_name_add(mn_dev, (uint16_t)xfer->actual_len);
    mn_step++;
    mn_wait = false;
    mn_time = to_ms_since_boot(get_absolute_time());
}

void midi_task(void)
{
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if (!mn_dev) {
        for (uint8_t i = 0; i < CFG_TUH_DEVICE_MAX; i++) {
            if (midi_name_todo & (1u << i)) {
                midi_name_todo &= ~(1u << i);
                mn_dev = i + 1;
                mn_step = 0;
                mn_wait = false;
                mn_time = now;
                break;
            }
        }
        if (!mn_dev)
            return;
    }
    if (!midi_is_mounted(mn_dev)) {
        mn_dev = 0;
        return;
    }
    if (mn_wait) {
        if (now - mn_time > 1000) {     // Pas de réponse : on abandonne
            mn_wait = false;
            mn_dev = 0;
        }
        return;
    }
    if (mn_step >= 2) {
        printf("MIDI %d: %s\n", mn_dev, midi_name[mn_dev - 1]);
        mn_dev = 0;
        return;
    }
    bool ok;
    if (mn_step == 0)
        ok = tuh_descriptor_get_manufacturer_string(mn_dev, 0x0409, mn_buf, sizeof(mn_buf), midi_name_cb, 0);
    else
        ok = tuh_descriptor_get_product_string(mn_dev, 0x0409, mn_buf, sizeof(mn_buf), midi_name_cb, 0);
    if (ok) {
        mn_wait = true;
        mn_time = now;
    } else if (now - mn_time > 500) {
        mn_step++;          // Pas de chaîne, ou canal toujours occupé
        mn_time = now;
    }
}
