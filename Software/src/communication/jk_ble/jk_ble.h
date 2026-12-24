#ifndef JK_BLE_H
#define JK_BLE_H

// Starts the task that keeps the JK balancers of jk_balancers.places connected over Bluetooth, fills in what they
// send and sets them up as jk_balancers.wanted says.
void start_jk_bluetooth();

#endif
