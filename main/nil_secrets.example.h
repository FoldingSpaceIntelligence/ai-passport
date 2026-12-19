// main/nil_secrets.example.h - template for main/nil_secrets.h (ignored by Git).
//
// Copy this file to main/nil_secrets.h and fill in the device token issued by
// nil-passport-backend (an entry of NIL_DEVICE_TOKENS in the server's .env).
// The build works without it; recordings then stay on the device. No
// third-party API key belongs here: speech recognition and the language model
// are called by the backend. The token ends up in the firmware in plain text,
// so revoke it on the server if a device is lost.
#pragma once

#define NIL_API_BASE_URL "https://nillin.space/nil-passport/api/v1"
#define NIL_DEVICE_TOKEN ""

/* Device token name on the server must be NIL_MEMBER_ID plus "-passport-01", e.g. john-passport-01. */
