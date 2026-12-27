# Wireless M-Bus repeater

Cheap w-MBus repeater for extending the range for telegrams.

### Credits and origin

This project contains a modified copy of the `wmbus_radio` component from
[Kustonium/esphome-wmbus-bridge-rawonly](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly)
(commit `58375da`, 27 December 2026). That project is itself based on work from
[SzczepanLeon/esphome-components](https://github.com/SzczepanLeon/esphome-components)
and wmbusmeters. See [NOTICE](NOTICE) for details.

**Changes made on 27 December 2026:**

- `components/wmbus_radio`: added transmit support for the SX1262
  (new file `transceiver_sx1262_tx.cpp`, changes in `transceiver.h`,
  `transceiver_sx1262.h`, `component.h` and `component.cpp`)
- removed all the unsupported boards for this feature, docs, tests and examples
- `components/wmbus_repeater`: new component with the repeater logic

The original project is receive-only by design and is not affiliated with this
one. Please report problems with this repeater here, not to the original author.

### AI assistance

Parts of the code were written with the help of AI.
