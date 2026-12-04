<p align="center">
  <img src="docs/images/hero.png" alt="Thrust stand: measuring a model rocket motor's thrust curve" width="100%">
</p>

<p align="center">
  <img alt="sensor" src="https://img.shields.io/badge/sensor-20%20kg%20load%20cell-222222?style=flat-square">
  <img alt="ADC" src="https://img.shields.io/badge/ADC-HX711-222222?style=flat-square">
  <img alt="UI" src="https://img.shields.io/badge/UI-Tkinter-222222?style=flat-square">
  <img alt="analysis" src="https://img.shields.io/badge/analysis-SciPy-222222?style=flat-square">
</p>

<p align="center">
  <b>A static test stand that records a rocket motor's thrust over time and works out its total impulse.</b><br>
  Load cell, HX711, Arduino, and a Python app for live plotting and analysis.
</p>

---

## Why this exists

Before a motor flies, you want its thrust curve: how hard it pushes and for how long. The area under that curve, the total impulse, decides how high the rocket goes. This stand measures it on the bench.

## How it works

![Load cell and HX711 into an Arduino, a Tk app for live plotting, then analysis and total impulse. Diagram by the author.](docs/images/flow.png)

1. **Measure.** The motor pushes on a 20 kg load cell read by an HX711.
2. **Stream.** An Arduino sends readings over serial.
3. **Record.** A Tkinter app plots thrust live and saves the run to CSV.
4. **Analyse.** `analysis.py` loads a run, plots the curve with hover readouts, and integrates it with Simpson's rule for total impulse.

## Features

- Live thrust plot during the burn.
- HX711 calibration script and a resampling and normalisation step for noisy runs.
- One click analysis of a saved run.

## Quickstart

```bash
pip install pyserial pandas matplotlib scipy mplcursors
python "PY plan/STA StandTest.py"     # live recording, set the COM port first
python analysis.py                   # pick a CSV to analyse
```
Upload `main.ino` to the Arduino and calibrate the HX711 (see `HX711_calibration 9564.3564.cc` and `XFW - HX711.py`) before the first test.

## Repository layout

```
main.ino                    Arduino + HX711 firmware
HX711_calibration ...cc     HX711 calibration code
PY plan/                    live recording app, resampling script
analysis.py                 thrust curve and total impulse
serial_weight_monitor.py    simple serial monitor
```

## Limitations and next steps

- The load cell reports kilograms, so total impulse comes out in kg·s. Multiplying by 9.81 gives the standard N·s used to classify motors.
- The serial port is hardcoded as COM5.
- A packaged Windows build used to sit in the repository. It has been removed; binaries belong in GitHub Releases.

## Credits

Built by Teerathap Yaisungnoen for static motor tests at the STA club, KMUTT.

## License

No license file yet. All rights reserved until one is added.
