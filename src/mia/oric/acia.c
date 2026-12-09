/*
 * Copyright (c) 2024 Sodiumlightbaby
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/* Emulating 6551 ACIA for modem connections */

/* Modifié le 2026-12-07 by GliouCNR©70 : sans modem USB (CDC) branché, l'ACIA
 * se relie au premier clavier USB-MIDI (usb/midi.c, pilote usb_midi_host).
 * Les paquets USB-MIDI deviennent un flux d'octets MIDI lu en $0380, et les
 * octets écrits en $0380 repartent vers le clavier en paquets (SysEx compris).
 * Les bauds sont ignorés en MIDI. Le modem garde la priorité.
 *
 * Modifié le 2026-12-07 by GliouCNR©70 : quand l'Oric envoie une demande
 * d'identité (F0 7E xx 06 01 F7), la LOCI glisse aussi dans le flux reçu le
 * nom USB du clavier : F0 7D 4E 41 4D 45 <nom en ASCII> F7 (7D = fabricant
 * « non commercial », 4E 41 4D 45 = "NAME" ; d'abord "NOM", modifié le
 * 2026-12-09 by GliouCNR©70). Les programmes qui ne le
 * connaissent pas l'ignorent comme n'importe quel SysEx.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "tusb.h"
#include "usb_midi_host.h"
#include "sys/ext.h"
#include "sys/mem.h"
#include "usb/cdc.h"
#include "usb/midi.h"
#include "oric/acia.h"

#define ACIA_CMD_DTR 0b00000001
#define ACIA_CMD_IRQ 0b00000010
#define ACIA_CMD_TXC 0b00001100
#define ACIA_CMD_ECH 0b00010000
#define ACIA_CMD_PEN 0b00100000
#define ACIA_CMD_PAR 0b11000000

#define ACIA_TXC_OFF 0b00000000
#define ACIA_TXC_TXI 0b00000100
#define ACIA_TXC_TXO 0b00001000
#define ACIA_TXC_BRK 0b00001100

#define ACIA_PAR_ODD 0b00000000
#define ACIA_PAR_EVN 0b01000000
#define ACIA_PAR_MRK 0b10000000
#define ACIA_PAR_SPC 0b11000000

#define ACIA_CTRL_BAUD 0b00001111
#define ACIA_CTRL_CLK  0b00010000
#define ACIA_CTRL_DATA 0b01100000
#define ACIA_CTRL_STOP 0b10000000

#define ACIA_STAT_PAR_ERR 0b00000001
#define ACIA_STAT_FRM_ERR 0b00000010
#define ACIA_STAT_OVR_ERR 0b00000100
#define ACIA_STAT_RX_FULL 0b00001000
#define ACIA_STAT_TX_EMPTY 0b00010000
#define ACIA_STAT_NOT_DCD  0b00100000
#define ACIA_STAT_NOT_DSR  0b01000000
#define ACIA_STAT_IRQ      0b10000000

volatile acia_io_t* acia_io;
volatile uint8_t acia_stat_base;
volatile uint8_t acia_stat_rx;
volatile uint8_t acia_stat_tx;
volatile uint8_t acia_stat_irq;
#define ACIA_UPDATE_STAT  acia_io->stat = acia_stat_base | acia_stat_tx | acia_stat_rx | acia_stat_irq

static int acia_dev;
static uint8_t acia_midi;   //Adresse USB du clavier MIDI relié, 0 si aucun
volatile uint8_t acia_tx_data;
volatile bool acia_cmd_todo;
volatile bool acia_ctrl_todo;

static bool acia_tx_irq_enable;
static bool acia_rx_irq_enable;
static bool acia_tx_brk_enable;
static bool acia_tx_echo_enable;
static uint8_t acia_data_bits;
static uint32_t acia_baud_rate;
static cdc_line_coding_parity_t acia_parity;
static cdc_line_coding_stopbits_t acia_stop_bits;
static cdc_control_line_state_t acia_line_state_dtr;
static cdc_control_line_state_t acia_line_state_rts;

bool acia_do_cmd(uint8_t cmd);
void acia_do_ctrl(uint8_t ctrl);

//Modifié le 2026-12-07 by GliouCNR©70 : 64 au lieu de 32, pour que le nom
//du clavier (jusqu'à 36 octets) tienne dans la file
#define ACIA_RX_BUFFER_SIZE 64
#define ACIA_RX_BUFFER_IDX_MASK 0x3F
static uint8_t acia_rx_buffer[ACIA_RX_BUFFER_SIZE];
volatile uint8_t acia_rx_buffer_head;
volatile uint8_t acia_rx_buffer_tail;

static uint8_t acia_id_pos;      //Octets de la demande d'identité déjà vus
static bool acia_name_todo;      //Nom du clavier à envoyer à l'Oric
static bool acia_rx_sysex;       //Le flux reçu est au milieu d'un SysEx

/* Repère la demande d'identité F0 7E xx 06 01 F7 dans les octets de l'Oric.
 */
static void acia_midi_watch(uint8_t data){
    static const uint8_t req[6] = {0xF0, 0x7E, 0x00, 0x06, 0x01, 0xF7};
    if(data >= 0xF8)
        return;     //Temps réel : peut arriver n'importe où
    if(data == 0xF0){
        acia_id_pos = 1;
        return;
    }
    if(acia_id_pos == 0)
        return;
    if(acia_id_pos == 2 || data == req[acia_id_pos]){   //xx = n'importe quel canal
        if(++acia_id_pos == 6){
            acia_name_todo = true;
            acia_id_pos = 0;
        }
    }else{
        acia_id_pos = 0;
    }
}

/* Place un octet reçu dans la file, en suivant les SysEx du clavier.
 */
static void acia_rx_put(uint8_t data){
    if(data == 0xF0)
        acia_rx_sysex = true;
    else if(data >= 0x80 && data < 0xF8)
        acia_rx_sysex = false;      //F7 ou tout autre octet d'état
    acia_rx_buffer[acia_rx_buffer_head] = data;
    acia_rx_buffer_head = (acia_rx_buffer_head + 1) & ACIA_RX_BUFFER_IDX_MASK;
}

/* Envoie le nom à l'Oric, entre deux messages du clavier et s'il y a la place.
 */
static void acia_midi_name(void){
    if(!acia_name_todo || acia_rx_sysex)
        return;
    const char *nom = midi_get_name(acia_midi);
    size_t n = strlen(nom);
    if(n == 0){
        acia_name_todo = false;     //Nom pas (encore) lu : rien à envoyer
        return;
    }
    uint8_t free = (acia_rx_buffer_tail - acia_rx_buffer_head - 2) & ACIA_RX_BUFFER_IDX_MASK;
    if(free < n + 7)
        return;                     //On réessaiera au tour suivant
    static const uint8_t debut[6] = {0xF0, 0x7D, 0x4E, 0x41, 0x4D, 0x45};   //"NAME"
    for(int i = 0; i < 6; i++)
        acia_rx_put(debut[i]);
    for(size_t i = 0; i < n; i++)
        acia_rx_put((uint8_t)nom[i] & 0x7F);
    acia_rx_put(0xF7);
    acia_name_todo = false;
}

void acia_set_base_status(uint8_t bit_mask, bool set){
    if(set){
        acia_stat_base |= bit_mask;
    }else{
        acia_stat_base &= ~bit_mask;
    }
}

bool acia_get_base_status(uint8_t bit){
    return(!!(acia_stat_base & bit));
}

/* Kernel events
 */

void acia_init(void){
    acia_io = (acia_io_t*)(&IOREGS(0x380));
    acia_reset(true);
    acia_dev = -1;
    acia_midi = 0;
    acia_rx_buffer_head = 0;
    acia_rx_buffer_tail = 0;
}

/* Envoi d'un octet vers l'appareil relié (modem ou clavier MIDI).
 * Faux si l'appareil ne peut pas le prendre maintenant (on réessaiera).
 */
static bool acia_link_write(uint8_t data){
    if(acia_midi){
        if(midi_tx_cables(acia_midi) == 0)
            return true;    //Clavier sans entrée MIDI : l'octet est perdu
        if(!tuh_midi_can_write_stream(acia_midi))
            return false;
        if(tuh_midi_stream_write(acia_midi, 0, &data, 1) != 1)
            return false;
        tuh_midi_stream_flush(acia_midi);   //N'envoie que les paquets complets
        return true;
    }
    if(!tuh_cdc_write_available(acia_dev))
        return false;
    if(!tuh_cdc_write(acia_dev, &data, 1))
        return false;
    tuh_cdc_write_flush(acia_dev);
    return true;
}

/* Réception MIDI : flux d'octets du clavier vers la file de réception.
 */
static void acia_midi_read(void){
    //Place libre, calculée comme pour le modem (la file n'est jamais pleine)
    uint8_t free = (acia_rx_buffer_tail - acia_rx_buffer_head - 2) & ACIA_RX_BUFFER_IDX_MASK;
    //tuh_midi_stream_read() peut dépasser bufsize de 2 octets (un message
    //de 3 octets commencé juste avant la limite) : on lui donne free-2.
    if(free < 3)
        return;
    uint8_t tmp[ACIA_RX_BUFFER_SIZE];
    uint8_t cable = 0;
    uint32_t n = tuh_midi_stream_read(acia_midi, &cable, tmp, free - 2);
    if(cable != 0)
        return;     //Seul le câble 0 passe
    for(uint32_t i = 0; i < n; i++)
        acia_rx_put(tmp[i]);
}

void acia_task(void){
    static uint8_t cnt = 0;
    bool fire_irq = false;
    if(acia_dev < 0 && !acia_midi){
        for(uint8_t i=0; i < CFG_TUH_CDC; i++){
        //Only hooking up to CDC devices with AT commands aka modems
        //TODO make configurable what CDC device to "mount"
            if(tuh_cdc_mounted(i) && cdc_is_modem(i)){
                acia_dev = i;
                //printf("ACIA on %d\n", acia_dev);
                acia_set_base_status(ACIA_STAT_NOT_DSR,false);
                acia_set_base_status(ACIA_STAT_NOT_DCD,false);
                if(acia_line_state_dtr != 0){
                    fire_irq = true;
                }
                break;
            }
        }
        if(acia_dev < 0){
            acia_midi = midi_get_dev();
            if(acia_midi){
                printf("ACIA on MIDI %d\n", acia_midi);
                acia_id_pos = 0;
                acia_name_todo = false;
                acia_rx_sysex = false;
                acia_set_base_status(ACIA_STAT_NOT_DSR,false);
                acia_set_base_status(ACIA_STAT_NOT_DCD,false);
            }
        }
        return;
    }

    if(acia_midi ? !midi_is_mounted(acia_midi) : !tuh_cdc_mounted(acia_dev)){
        printf("ACIA lost\n");
        acia_dev = -1;
        acia_midi = 0;
        acia_rx_buffer_head = 0;
        acia_rx_buffer_tail = 0;
        acia_id_pos = 0;
        acia_name_todo = false;
        acia_rx_sysex = false;
        acia_set_base_status((ACIA_STAT_NOT_DSR | ACIA_STAT_NOT_DCD) ,true);
        if(acia_line_state_dtr != 0){
            fire_irq = true;
        }
        return;
    }
    if(acia_midi){
        tuh_midi_stream_flush(acia_midi);   //Paquets restés en attente
    }
    if(acia_line_state_dtr != 0){
        if(!acia_stat_tx){
            {
                if(acia_link_write(acia_tx_data)){
                    if(acia_midi)
                        acia_midi_watch(acia_tx_data);  //Une fois par octet parti
                    __dmb();
                    acia_stat_tx = ACIA_STAT_TX_EMPTY;
                    if(acia_tx_echo_enable){
                        acia_io->data = acia_tx_data;
                        __dmb();
                        acia_stat_rx = ACIA_STAT_RX_FULL;
                        if(acia_rx_irq_enable){
                            fire_irq = true;
                        }
                    }else if(acia_tx_irq_enable){
                        fire_irq = true;
                    }
                }
            }
        }
        if(acia_midi){
            acia_midi_name();
            acia_midi_read();
        }else{
        uint32_t acia_rx_available = tuh_cdc_read_available(acia_dev);
        if(acia_rx_available > 0){
            uint8_t len = acia_rx_buffer_tail - acia_rx_buffer_head - 2; //Only overlap when empty (keep 1 extra distance)
            len &= ACIA_RX_BUFFER_IDX_MASK; //Truncate len
            if(len > (ACIA_RX_BUFFER_SIZE - acia_rx_buffer_head))       //Truncate wrapping loads
                len = ACIA_RX_BUFFER_SIZE - acia_rx_buffer_head;
            acia_rx_buffer_head += tuh_cdc_read(acia_dev, &acia_rx_buffer[acia_rx_buffer_head], len);
            acia_rx_buffer_head &= ACIA_RX_BUFFER_IDX_MASK; //Wrap index
        }
        }
        if(!acia_stat_rx){
            if(acia_rx_buffer_head != acia_rx_buffer_tail){
                acia_io->data = acia_rx_buffer[acia_rx_buffer_tail];
                acia_rx_buffer_tail = (acia_rx_buffer_tail + 1) & ACIA_RX_BUFFER_IDX_MASK;
                __dmb();
                acia_stat_rx = ACIA_STAT_RX_FULL;
                if(acia_rx_irq_enable){
                    fire_irq = true;
                }
                cnt = 255;
            }
        }else{
            if(0 == --cnt && acia_rx_irq_enable){
                fire_irq = true;
            }
        }
    }
    if(acia_cmd_todo){
        //printf("ACIA cmd %02x\n", acia_io->cmd);
        bool cmd_fire_irq = acia_do_cmd(acia_io->cmd);
        fire_irq = fire_irq || cmd_fire_irq;
        acia_cmd_todo = false;
    }
    if(acia_ctrl_todo){
        //printf("ACIA ctrl %02x\n", acia_io->ctrl);
        acia_do_ctrl(acia_io->ctrl);
        acia_ctrl_todo = false;
    }

    __dmb();
    if(fire_irq){
        acia_stat_irq = ACIA_STAT_IRQ;
        ext_put(EXT_IRQ,true);
        acia_io->stat = acia_stat_base | acia_stat_tx | acia_stat_rx | ACIA_STAT_IRQ;   //Race free irq assign
        __dmb();
        ext_put(EXT_IRQ,false);
    }else{
        ACIA_UPDATE_STAT;
    }
}


void acia_stop(){
    //printf("acia_stop()\n");
    acia_dev = -1;
    acia_midi = 0;
    acia_rx_buffer_head = 0;
    acia_rx_buffer_tail = 0;
    acia_reset(true);
}

bool acia_do_cmd(uint8_t cmd){
    bool fire_irq = false;
    if(!!(cmd & ACIA_CMD_DTR)){
        acia_line_state_dtr = CDC_CONTROL_LINE_STATE_DTR;
        if(acia_get_base_status(ACIA_STAT_NOT_DCD))
            fire_irq = true;
        acia_set_base_status(ACIA_STAT_NOT_DCD,false);
    }else{
        acia_line_state_dtr = 0;
        acia_set_base_status(ACIA_STAT_NOT_DCD,true);
    }
    acia_rx_irq_enable = !(cmd & ACIA_CMD_IRQ);
    
    if(!!(cmd & ACIA_CMD_TXC))
        acia_line_state_rts = CDC_CONTROL_LINE_STATE_RTS;
    else
        acia_line_state_rts = 0;

    acia_tx_irq_enable = (cmd & ACIA_CMD_TXC) == 0x04;
    acia_tx_brk_enable = (cmd & ACIA_CMD_TXC) == 0x0C;
    acia_tx_echo_enable = !!(cmd & ACIA_CMD_ECH);
    
    if(!!(cmd & ACIA_CMD_PEN)){
        switch(cmd & ACIA_CMD_PAR){
            case(ACIA_PAR_ODD):
                acia_parity = CDC_LINE_CODING_PARITY_ODD;
                break;
            case(ACIA_PAR_EVN):
                acia_parity = CDC_LINE_CODING_PARITY_EVEN;
                break;
            case(ACIA_PAR_MRK):
                acia_parity = CDC_LINE_CODING_PARITY_MARK;
                break;
            case(ACIA_PAR_SPC):
                acia_parity = CDC_LINE_CODING_PARITY_SPACE;
                break;
            default:
                break;
        }
    }else{
        acia_parity = CDC_LINE_CODING_PARITY_NONE;
    }
    tuh_cdc_set_control_line_state(acia_dev, acia_line_state_dtr | acia_line_state_rts, NULL, 0);
    tuh_cdc_set_data_format(acia_dev, acia_stop_bits, acia_parity, acia_data_bits, NULL, 0);
    return fire_irq;
}

void acia_do_ctrl(uint8_t ctrl){
    switch(ctrl & ACIA_CTRL_BAUD){
        case(0b0000):
            acia_baud_rate = 115200;  //w65c51 style
            break;
        case(0b0001):
            acia_baud_rate = 50;
            break;
        case(0b0010):
            acia_baud_rate = 75;
            break;
        case(0b0011):
            acia_baud_rate = 110; //109.92
            break;
        case(0b0100):
            acia_baud_rate = 135; //134.58
            break;
        case(0b0101):
            acia_baud_rate = 150;
            break;
        case(0b0110):
            acia_baud_rate = 300;
            break;
        case(0b0111):
            acia_baud_rate = 600;
            break;
        case(0b1000):
            acia_baud_rate = 1200;
            break;
        case(0b1001):
            acia_baud_rate = 1800;
            break;
        case(0b1010):
            acia_baud_rate = 2400;
            break;
        case(0b1011):
            acia_baud_rate = 3600;
            break;
        case(0b1100):
            acia_baud_rate = 4800;
            break;
        case(0b1101):
            acia_baud_rate = 7200;
            break;
        case(0b1110):
            acia_baud_rate = 9600;
            break;
        case(0b1111):
            acia_baud_rate = 19200;
            break;
        default:
            break;
    }
    //Ignoring ACIA_CTRL_CLK for now, assume baud is 0 when ext clk is used
    acia_data_bits = 8 - ((ctrl & ACIA_CTRL_DATA)>>5);
    if(!!(ctrl & ACIA_CTRL_STOP)){
        if(acia_data_bits == 5 && acia_parity != CDC_LINE_CODING_PARITY_NONE){
            acia_stop_bits = CDC_LINE_CODING_STOP_BITS_1_5;
        }else if(acia_data_bits == 8 && acia_parity != CDC_LINE_CODING_PARITY_NONE){
            acia_stop_bits = CDC_LINE_CODING_STOP_BITS_1;
        }else{
            acia_stop_bits = CDC_LINE_CODING_STOP_BITS_2;
        }

    }else{
        acia_stop_bits = CDC_LINE_CODING_STOP_BITS_1;
    }
    tuh_cdc_set_baudrate(acia_dev, acia_baud_rate, NULL, 0);
    tuh_cdc_set_data_format(acia_dev, acia_stop_bits, acia_parity, acia_data_bits, NULL, 0);
}


/* Action loop interface functions. Time critical. Runs on other core */

void __not_in_flash() acia_reset(bool hw_reset){
    if(hw_reset){
        // IOREGS(ACIA_IO_DATA) = 0;
        // IOREGS(ACIA_IO_STAT) = ACIA_STAT_TX_EMPTY | ACIA_STAT_NOT_DSR | ACIA_STAT_NOT_DCD;
        // IOREGS(ACIA_IO_CMD)  = ACIA_CMD_IRQ;
        // IOREGS(ACIA_IO_CTRL) = 0;
        acia_io->regs = (ACIA_CMD_IRQ << 16);
        acia_stat_irq = 0x00;
        acia_stat_rx = 0x00;
        acia_stat_tx = ACIA_STAT_TX_EMPTY;
        acia_stat_base = ACIA_STAT_NOT_DSR | ACIA_STAT_NOT_DCD;
    }else{
        acia_stat_base &= ~ACIA_STAT_OVR_ERR;
        acia_io->data = 0;
        acia_io->cmd  = (acia_io->cmd & 0xe0) | ACIA_CMD_IRQ;
    }
    ACIA_UPDATE_STAT;
}

void __not_in_flash() acia_read(void){
    //acia_io->stat &= ~ACIA_STAT_RX_FULL;
    __dmb();
    acia_stat_rx = 0x00;
    ACIA_UPDATE_STAT;
}

void __not_in_flash() acia_clr_irq(void){
    //acia_io->stat &= ~ACIA_STAT_IRQ;
    __dmb();
    acia_stat_irq = 0x00;
    ACIA_UPDATE_STAT;
}

void __not_in_flash() acia_write(uint8_t data){
    acia_tx_data = data;
    __dmb();
    acia_stat_tx = 0x00;
    ACIA_UPDATE_STAT;
}

void __not_in_flash() acia_cmd(uint8_t data){
    acia_io->cmd = data;
    __dmb();
    acia_cmd_todo = true;
}
void __not_in_flash() acia_ctrl(uint8_t data){
    acia_io->ctrl = data;
    __dmb();
    acia_ctrl_todo = true;
}
