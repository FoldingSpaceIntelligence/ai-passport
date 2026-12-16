// main/nil_secrets.example.h - template for main/nil_secrets.h (ignored by Git).
//
// Copy this file to main/nil_secrets.h and fill in your own keys. The build
// works without it; recordings then stay untranscribed. Keys end up in the
// firmware image in plain text, so anyone holding the device can read them.
#pragma once

// Volcengine speech recognition (recording file recognition, flash mode).
#define NIL_VOLC_API_KEY ""

// OpenAI-compatible chat completions endpoint for the minutes.
#define NIL_LLM_BASE_URL "https://example.com/v1"
#define NIL_LLM_API_KEY ""
#define NIL_LLM_MODEL "deepseek-v4-pro"
