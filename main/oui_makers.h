#pragma once
/* Device maker from a MAC address (public IEEE MA-L registry, see tools/makers.py). */
#include <stdint.h>
#include <stddef.h>

/* The maker of a device from the first three bytes of its address (display order),
 * or NULL. Private, randomised addresses have no maker. */
const char *oui_maker(const uint8_t *mac);
/* For access points: extra networks often use the maker's address with the
 * locally-administered bit set, so look past that bit. */
const char *oui_maker_radio(const uint8_t *mac);
