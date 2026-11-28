# Car Safety System — ESP32 accident & fire detection

Wokwi ESP32 sketch (class project) that monitors a car for accidents and fire,
and reports each new incident to the deployed **Smart Road Accident Detection
API**. The worker mobile app receives the incidents from that same backend.

## Detection

| Signal | Sensor | Rule |
| --- | --- | --- |
| Accident | MPU6050 | `impact = \|a\| − 9.81` above **15.0 m/s²** |
| Fire | DHT22 / MQ-2 | temperature ≥ **60 °C** or gas ADC ≥ **1800** |

Green LED = normal, red = accident, yellow = fire, both = accident + fire.
The valve opens on fire. The buzzer sounds while any alert is active, and the
LCD + serial monitor show the live state.

## Backend reporting

On every new alert the sketch sends:

```
POST {API_BASE_URL}/api/accidents
Content-Type: application/json
X-Device-Id: {DEVICE_ID}
X-Timestamp: {unix seconds}
X-Signature: {hex HMAC-SHA256(DEVICE_SECRET, exact request body)}
```

Body:

```json
{
  "type": "ACCIDENT",
  "latitude": 9.019200,
  "longitude": 38.752500,
  "impact": 18.40,
  "temperature": 24.70,
  "gas": 410
}
```

`type` is `ACCIDENT` or `FIRE`. The timestamp comes from NTP, synced in
`setup()`. HTTPS is accepted without certificate validation — fine for this
class demo, not for production.

## Configure

Set the three constants near the top of `sketch.ino`:

```cpp
const char* API_BASE_URL  = "https://your-api.example.com";
const char* DEVICE_ID     = "car-safety-01";
const char* DEVICE_SECRET = "<device HMAC secret>";
```

With `API_BASE_URL` empty the sketch keeps working and alerts only print to the
serial monitor.

## Backend endpoints used elsewhere

- `POST /api/auth/register`, `POST /api/auth/login` — worker accounts
- `GET /api/accidents`, `GET /api/accidents/:id` — incident list / detail
- `PATCH /api/accidents/:id/status` — PENDING → ACKNOWLEDGED → RESOLVED
- `POST/DELETE /api/workers/me/devices` — Android push tokens
- `GET /api/health` — no authentication

## Preview

The browser preview is a replica of `sketch.ino` (same thresholds, LCD lines,
LEDs, valve and alert logic). It shows the signed request the sketch would make
when an alert fires.
