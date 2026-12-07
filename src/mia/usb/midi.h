/*
 * Créé le 2026-12-07 by GliouCNR©70
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/* Claviers USB-MIDI branchés sur la LOCI (pilote usb_midi_host).
 * L'ACIA imitée ($0380) s'y relie quand aucun modem n'est branché.
 */

#ifndef _MIDI_H_
#define _MIDI_H_

#include <stdint.h>
#include <stdbool.h>

// Adresse USB du premier appareil MIDI monté, 0 si aucun.
uint8_t midi_get_dev(void);

// Vrai si cet appareil MIDI est toujours monté.
bool midi_is_mounted(uint8_t dev_addr);

// Nombre de sorties MIDI (câbles) de l'appareil : 0 = il ne reçoit rien.
uint8_t midi_tx_cables(uint8_t dev_addr);

#endif /* _MIDI_H_ */
