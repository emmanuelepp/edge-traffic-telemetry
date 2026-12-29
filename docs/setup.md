# Setup

All of this goes in `configs/config.local.yaml`. Git ignores that file, because the URL of a camera carries its password.

## Camera

Change these values in the file:

```yaml
source:
  uri: "rtsp://user:password@camera/stream"
  fps: 20

detection:
  zone: [[0.0, 0.4], [1.0, 0.5], [1.0, 0.8], [0.0, 0.7]]

counting:
  line: 0.72
```

- `fps` is the frame rate in the settings of the camera. Without it the pipeline uses the one the stream reports, which is sometimes wrong.
- `zone` is the part of the image to watch, as `[x, y]` corners between 0 and 1. Leave it empty to use the whole image.
- `line` is a vertical line, as a fraction of the width. A vehicle counts when its center crosses it from left to right, so put it where vehicles are easy to see.

Pickups and cargo vans count as trucks.

If vehicles are missed or counted twice, try the `tracking` section:

- `start_confidence`: how sure the detector must be to start following a vehicle.
- `max_distance`: how far from its expected position a vehicle can appear, in standard deviations.
- `max_lost_seconds`: how long to remember a vehicle that is out of sight, for example behind a sign.

A camera on WiFi loses some images when the signal is weak. A few broken images don't matter, and if the camera drops, the pipeline reconnects. Set `OPENCV_FFMPEG_DEBUG=1` to see the errors of the decoder.

## Speed

The lane dashes work as a ruler. In the United States most are 10 ft long with gaps of 30 ft (3.048 and 9.144 m), but check yours. Write the pixel where each dash starts and ends in `configs/road.local.yaml`:

```yaml
image: [2880, 1616]
dash: 3.048
gap: 9.144
lines:
  - [[[90, 800], [210, 820]], [[760, 900], [1000, 930]], [[1860, 1000], [2120, 1010]]]
  - [[null, [40, 860]], [[590, 960], [850, 1000]], [[1860, 1090], [2160, 1100]]]
```

- Start with the line farthest from the camera, and list its dashes in the direction of traffic.
- Every line starts with the dash of the same column. Use `null` for an end outside the image.

Then run this on the PC and paste the result into `configs/config.local.yaml`:

```bash
uv run tools/calibrate_road.py
```

Do it again if the camera moves. On ten vehicles of a known model, the length measured this way was 4% short on average.

The table shows `no speed` when a vehicle is hard to see, or when the result is below 2 mph or above 100 mph.

## Color

```yaml
color:
  black: 4.2
  white: 7.4
```

The numbers are the light that comes from the side of the vehicle, where 100 is a fully white pixel. Below `black` it is black, above `white` it is white, and gray in between. Red and blue need a clear tint. Silver and beige count as gray.

These values suit one camera behind a window, so expect to change them. The pipeline also learns the haze that the window adds and removes it, which takes about ten minutes. Until then the colors are less reliable.

## Dashboard

The Raspberry Pi runs [Mosquitto](https://mosquitto.org) to receive the records, [Telegraf](https://www.influxdata.com/time-series-platform/telegraf/) to move them to PostgreSQL, and [Grafana](https://grafana.com) to show them. Copy `deploy/` to it and, with Docker installed, run:

```bash
cd deploy
./setup.sh
docker compose up -d
```

`setup.sh` creates random passwords in `deploy/.env`. Copy `MQTT_JETSON_PASSWORD` to the configuration on the Jetson:

```yaml
mqtt:
  host: raspberrypi
  port: 1883
  user: jetson
  password: "..."
```

From then on, each vehicle from a live camera is also sent as a message like this one. Video files are not sent.

```json
{"id":"1767032881250-000007","time":1767032901500,"type":"car","color":"white","speed_mph":31.3}
```

If the network goes down, the records wait in `output/outbox` and are sent when it comes back.

The messages are not encrypted, so don't open port 1883 to the internet.

Grafana is not included. To add the dashboard to one that already runs on the same Raspberry Pi, copy these to its provisioning folder and restart it:

| File | Destination |
|---|---|
| `deploy/grafana/datasource.yaml` | `datasources/traffic.yaml` |
| `deploy/grafana/traffic.json` | `dashboards/traffic.json` |
| The value of `GRAFANA_DB_PASSWORD`, without a line break at the end | `traffic-password` |
