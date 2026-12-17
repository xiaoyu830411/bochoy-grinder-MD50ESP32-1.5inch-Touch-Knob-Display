#ifndef RECIPE_SEED_H
#define RECIPE_SEED_H

#include "recipe_store.h"

recipe_store_result_t recipe_seed_if_pristine(recipe_store_t *store);
recipe_store_result_t recipe_seed_reset(recipe_store_t *store);

#endif
