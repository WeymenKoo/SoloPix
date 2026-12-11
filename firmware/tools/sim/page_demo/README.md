# README simulation

Makes [`docs/sim/sim_looks.gif`](../../../../docs/sim/sim_looks.gif): the firmware's own beat detector, light show
and safety limits, unmodified, hearing a synthesized track through a simulated microphone, drawn at the RevA LED
positions from [`led_map_RevA.csv`](../../../../hardware/RevA/Docs/led_map_RevA.csv). Needs ffmpeg and
`pip install opencv-python-headless` on top of `../requirements.txt`.

```sh
cd firmware/tools/sim/page_demo
c++ -O2 -std=c++17 -shared -fPIC -I../../../lib/beat -I../../../src layout_show.cpp \
    ../../../lib/beat/BeatDetector.cpp ../../../src/Show.cpp -o layout_show.so
python3 gen_audio.py && python3 run_sim.py && python3 render_gif.py looks
```
