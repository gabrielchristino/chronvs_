#pragma once

#include <stdbool.h>

#define CHRONVS_CALCULATOR_TEXT_SIZE 65

/* Evaluates + - * / with precedence, signs, decimals and parentheses (the
 * keypad shows x but writes *). On failure returns
 * false and points error at a short Portuguese message. Pure function. */
bool chronvs_calculator_evaluate(const char *expression, double *value,
                                 const char **error);
