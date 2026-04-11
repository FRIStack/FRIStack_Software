#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IFACE_TYPE_PROG  = 0,  /* programming header  (RST, BOOT, UART TX/RX) */
    IFACE_TYPE_UART  = 1,  /* UART header          (TX, RX)                */
    IFACE_TYPE_I2C   = 2,  /* I2C header           (SDA, SCL)              */
    IFACE_TYPE_SPI   = 3,  /* SPI header           (MOSI, MISO, SCK, CS)   */
    IFACE_TYPE_CAN   = 4,  /* CAN bus header       (TX, RX)                */
    IFACE_TYPE_I2S   = 5,  /* I2S header           (LRCK, DIN, DOUT)       */
    IFACE_TYPE_GPIO  = 6,  /* general-purpose GPIO pin(s)                  */
    IFACE_TYPE_EXT   = 7,  /* extension / custom — user-defined meaning    */
} iface_type_t;

#define IFACE_F_ENABLED   (1u<<0)  /* interface is powered / functional        */
#define IFACE_F_ACTIVE    (1u<<1)  /* a driver or external device is using it  */
#define IFACE_F_FAULT     (1u<<2)  /* fault detected (e.g. short, timeout)     */
#define IFACE_F_READONLY  (1u<<3)  /* cannot be disabled by software           */
#define IFACE_F_REMOTE    (1u<<4)  /* last state change was a remote CAN cmd   */

/* ------------------------------------------------------------------ */
/* Physical pin assignment (4 slots; -1 = not connected / N/A)       */
/*                                                                    */
/* Slot semantics by interface type:                                  */
/*   PROG : p[0]=RST    p[1]=BOOT   p[2]=TX    p[3]=RX               */
/*   UART : p[0]=TX     p[1]=RX     p[2]=-1    p[3]=-1               */
/*   I2C  : p[0]=SDA    p[1]=SCL    p[2]=-1    p[3]=-1               */
/*   SPI  : p[0]=MOSI   p[1]=MISO   p[2]=SCK   p[3]=CS               */
/*   CAN  : p[0]=TX     p[1]=RX     p[2]=-1    p[3]=-1               */
/*   I2S  : p[0]=LRCK   p[1]=DIN    p[2]=DOUT  p[3]=-1               */
/*   GPIO : p[0]=pin    p[1]=-1     p[2]=-1    p[3]=-1               */
/*   EXT  : user-defined                                              */
/* ------------------------------------------------------------------ */
typedef struct {
    int8_t p[4];
} iface_pins_t;

/* Convenience constructors (use as struct initialiser) */
#define IFACE_PINS_PROG(rst, boot, tx, rx)        { .p = { (rst),  (boot), (tx),   (rx)  } }
#define IFACE_PINS_UART(tx, rx)                   { .p = { (tx),   (rx),   -1,     -1    } }
#define IFACE_PINS_I2C(sda, scl)                  { .p = { (sda),  (scl),  -1,     -1    } }
#define IFACE_PINS_SPI(mosi, miso, sck, cs)       { .p = { (mosi), (miso), (sck),  (cs)  } }
#define IFACE_PINS_CAN(tx, rx)                    { .p = { (tx),   (rx),   -1,     -1    } }
#define IFACE_PINS_I2S(lrck, din, dout)           { .p = { (lrck), (din),  (dout), -1    } }
#define IFACE_PINS_GPIO(pin)                      { .p = { (pin),  -1,     -1,     -1    } }

/* ------------------------------------------------------------------ */
/* Static descriptor — one entry per physical interface               */
/* Embed in a const array; pointer must outlive the application.      */
/* ------------------------------------------------------------------ */
typedef struct {
    uint8_t      id;          /* unique within this board, 0-based            */
    iface_type_t type;
    const char  *name;        /* short token used in CLI: "uart0", "i2c", …  */
    const char  *label;       /* human description printed in iface list      */
    iface_pins_t pins;
    uint8_t      init_flags;  /* IFACE_F_* applied at iface_mgr_init() time   */

    /*
     * Optional hw callbacks — NULL means flag-update only.
     * Return ESP_OK to allow the state change; any error refuses it.
     */
    esp_err_t (*on_enable)(uint8_t id);
    esp_err_t (*on_disable)(uint8_t id);
} iface_desc_t;

/*
 * Register the board's interface table.
 * descs[] must remain valid for the lifetime of the application.
 * State flags are initialised from each desc.init_flags.
 */
esp_err_t iface_mgr_init(const iface_desc_t *descs, uint8_t count);

/* Number of registered interfaces (0 before iface_mgr_init). */
uint8_t iface_mgr_count(void);

/* Descriptor and flag accessors — return NULL / 0 for invalid id. */
const iface_desc_t *iface_mgr_get_desc(uint8_t id);
uint8_t             iface_mgr_get_flags(uint8_t id);
bool                iface_mgr_is_enabled(uint8_t id);
bool                iface_mgr_is_active(uint8_t id);

/* Find by short name ("uart0", "i2c", …). Returns NULL if not found. */
const iface_desc_t *iface_mgr_find_by_name(const char *name);

/*
 * Enable / disable an interface.
 * Calls on_enable / on_disable callback if set.
 * disable() refuses if IFACE_F_READONLY is set.
 */
esp_err_t iface_mgr_enable(uint8_t id);
esp_err_t iface_mgr_disable(uint8_t id);

/* Called by the owning driver to mark the interface as in-use. */
void iface_mgr_set_active(uint8_t id, bool active);

/* Called to mark / clear a fault condition. */
void iface_mgr_set_fault(uint8_t id, bool fault);

/* Print one-line status line for interface id. */
void iface_mgr_print_one(uint8_t id);

/* Print status for all registered interfaces. */
void iface_mgr_print_all(void);

/*
 * Register the "iface" top-level CLI command.
 * Subcommands: list | info <id|name> | enable <id|name> | disable <id|name>
 * Call after iface_mgr_init() and after the ESP console is initialised.
 */
void iface_mgr_cli_register(void);

#ifdef __cplusplus
}
#endif
