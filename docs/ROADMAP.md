# Roadmap: the concert-scale version

> Ideas, not commitments. Written for an earlier, larger design with an IMU and a colour sensor. SoloPix RevA left both
> out to get a first board built, so the sensor items below would come back on a later revision.

The goal is a band that rivals venue wristbands. Those are remote-controlled and do nothing until
the venue's emitters tell them to. This band already hears the music and feels the wearer, so it
works anywhere. The plan keeps that and adds bands agreeing with each other, and a way for a show
to take control. Nothing here is written yet.

## What a board should reserve

| Reserve | Why |
|---|---|
| Colour-sensor footprint on I²C with a clear view out (not on RevA) | Match the palette to the room's lighting |
| Antenna keep-out per the module datasheet, at the edge, away from the wrist | Every sync feature depends on range through a crowd |
| 3V3 ≥ 500 mA, cell sized for the radio | Listening costs more than the whole band does today |
| Test pads on SDA, SCL, 3V3, GND | Bodge a sensor on before the next spin |
| Two-slot OTA partition layout, 4 MB flash | Update a box of bands over the air |

## Colour from the room

The sensor must see the room, not the band's own LEDs: its own window, an opaque wall to the
diffuser. Integrate 50–100 ms (stage lights are PWM-dimmed), smooth over a second or two, use hue
and saturation only, read during frames the show drew dark, fall back to built-in palettes when
the room is dark or white. A new palette source in `Show` with "match" or "complement".

## Bands that agree (ESP-NOW, no venue equipment)

- **Shared beat:** bands broadcast tempo and phase with confidence; neighbours pull toward the most
  confident. This also covers the off-beat weakness: the group outvotes the band that got it wrong.
- **Shared look and palette**, and **effects that travel** (a flick ripples outward by signal strength).
- **Cost:** the C3's receiver draws ~80 mA. Bands keep their own tempo clock, so listening in short
  windows (one packet per bar) should add only a few mA. Budget 500 mAh if group sync matters.

## Show control

A cheap ESP32 at the desk broadcasting cues (colour, look, blackout), optionally bridged from
Art-Net / sACN so the crowd patches like a fixture. Bands fall back to their own ears out of range.
Infrared (how large-venue bands are aimed at sections) needs a 38 kHz receiver and one GPIO.

## Keeping it unpredictable (ideas)

Build-up detection (rising onset rate → fill, release on the drop); song memory (the chorus is back
→ bring back its pattern); rare looks a few times a night; arm raised tilts the sweep; section
brightness following loudness over tens of seconds; call and response between bands; one shared
seed (`Show::seed()` exists) so a whole crowd changes pattern on the same beat. Excluded on
purpose: anything faster than the beat.

## The spare-pin question

All 13 usable pins are taken. The colour sensor, radio features and a phone page need none; an IR
receiver or a vibration motor need one each. Best ways to free a pin: one button instead of two
(the breadboard already runs on one) → drop charger STAT → a bigger module (ESP32-S3 / C6; the S3
also has an FPU). An I²C port expander doesn't help: its pins can't wake the chip.
