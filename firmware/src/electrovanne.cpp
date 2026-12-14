#include "electrovanne.h"

#include <driver/gpio.h>

namespace {

constexpr gpio_num_t brocheRelais = GPIO_NUM_25;
constexpr bool relaisActifBas = true;

}

namespace electrovanne {

void initialiser() {
    fermer();
    gpio_set_direction(brocheRelais, GPIO_MODE_OUTPUT);
}

void ouvrir() {
    gpio_set_level(brocheRelais, relaisActifBas ? 0 : 1);
}

void fermer() {
    gpio_set_level(brocheRelais, relaisActifBas ? 1 : 0);
}

}
