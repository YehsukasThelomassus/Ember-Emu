# Controllers in Ember

Mouse and keyboard are one way to play. A controller is the other, and it needs no special setup: connect it before or while
Ember runs, then pick it under **Emulation > Configure > Controls**, or let Auto Setup give it to Player 1.

| Controller | Connection | What works beyond buttons and sticks |
| --- | --- | --- |
| Xbox and other XInput pads | USB, Bluetooth, wireless adapter | Rumble, trigger rumble |
| DualShock 4, DualSense | USB, Bluetooth | Motion, rumble. DualSense: haptics that follow the frequency, over USB |
| Switch Pro Controller, Joy-Con | Bluetooth, USB | Motion, rumble |
| Switch 2 Pro Controller | USB, Bluetooth LE | Motion, rumble |
| Joy-Con 2 | In the charging grip over USB, or wireless through the separate program JoyCon2Link (Controls > Advanced > *Joy-Con 2 through JoyCon2Link*) | Motion, rumble, mouse sensor for games that use it |
| Anything else SDL 3 knows | | Whatever SDL reports |

- **Motion aiming:** in Ocarina of Time the game's own "Aim with Motion Controls" works with every controller that has a gyro.
- **A controller that drops out** keeps its player when it comes back. A second controller stays apart from the first.
- **One thing at a time:** turn off Steam Input for Ember if buttons arrive twice.

## What was tested

The protocols, rumble curves, reconnecting and two players at once have unit tests, most of them Lichii's, and they pass with
**simulated controllers**. We have not played with each of these controllers on Ember. If yours misbehaves, or works, please
[tell us](../../../../issues/new/choose): name the controller, how it is connected, and what Windows calls it.

## Where it comes from

Fritchii 6.5 has SDL controllers, Joy-Con and the Pro Controller. Switch 2 controllers, DualSense haptics, trigger rumble and the
reconnecting come from [Lichii](https://github.com/zortos293/Lichii) and its contributors. Lichii also has RenHDrum, an optional
HD rumble engine. Ember doesn't include it.
