// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// hot.h -- HOT(name): a function that runs all the time, in the cart's
// section for those (the tests on the computer leave it out).
#pragma once
#if defined(__arm__)
#define HOT(name) __attribute__((noinline, section(".time_critical.spyhunt"))) name
#else
#define HOT(name) name
#endif
