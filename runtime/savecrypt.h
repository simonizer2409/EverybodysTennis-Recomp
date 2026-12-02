#pragma once
#include <stdint.h>
// PSP savedata decryption (savecrypt.c): importing saves from a real PSP or PPSSPP.

// crypt mode from the first byte of PARAM.SFO's SAVEDATA_PARAMS (0x41 -> 5, 0x21 -> 3, 0x01 -> 1, 0 -> 0)
int savecrypt_mode_of_params(uint8_t params0);

// decrypts in place: data = 16-byte header + encrypted body (*len bytes, multiple of 16); on success the
// plain data is at data[0..*len) (*len reduced by 16). gamekey: the game's 16-byte savedata key (modes
// 3 and 5) or NULL; expected_hash: the file's hash from SAVEDATA_FILE_LIST to verify, or NULL.
// Returns 0, or <0 (-5: hash mismatch, -10: mode bound to the original console)
int savecrypt_decrypt(int mode, uint8_t *data, int *len, const uint8_t *gamekey, const uint8_t *expected_hash);
