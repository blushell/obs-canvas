# obs-websocket requests 📎
 
Canvas Docks registers custom requests with [obs-websocket](https://github.com/obsproject/obs-websocket) (built into OBS 28 and later). Use them from Stream Deck, Touch Portal, Streamer.bot, scripts or any other obs-websocket client to control the toolbar's **Go Live** button.

They act on every output in **Aitum Multistream** (main stream included), the same as clicking the button. If Aitum Multistream isn't loaded, they do nothing.

## How to call them

Send a `CallVendorRequest` with `vendorName` set to `obs-canvas-docks` and `requestType` set to one of the requests below. None of them take any `requestData`.

```json
{
  "op": 6,
  "d": {
    "requestType": "CallVendorRequest",
    "requestId": "1",
    "requestData": {
      "vendorName": "obs-canvas-docks",
      "requestType": "ToggleGoLive"
    }
  }
}
```

Your client returns the plugin's answer in `responseData.responseData`.

## Requests

| Request          | What it does                                                                 |
| ---------------- | ---------------------------------------------------------------------------- |
| `ToggleGoLive`   | Goes live if nothing is live, otherwise ends every running stream.           |
| `GoLive`         | Starts every stopped output. Main stream first, then the rest once it's up.  |
| `EndStream`      | Stops every running output.                                                  |
| `GetGoLiveState` | Changes nothing. Reports whether anything is live.                           |

### `ToggleGoLive`

Same as clicking the Go Live / End Stream button.

```json
{ "action": "start", "live": false, "liveOutputs": 0 }
```

### `GoLive`

Starts every output that isn't live. The main stream starts first; outputs that share its encoder start once it's live (up to 30 seconds later).

```json
{ "action": "start", "live": false, "liveOutputs": 0 }
```

### `EndStream`

Stops every output that's live.

```json
{ "action": "stop", "live": true, "liveOutputs": 3 }
```

### `GetGoLiveState`

```json
{ "live": true, "liveOutputs": 3 }
```

## Response fields

| Field         | Type   | Meaning                                                              |
| ------------- | ------ | -------------------------------------------------------------------- |
| `action`      | string | `start` or `stop`: what the request is doing. Not in `GetGoLiveState`. |
| `live`        | bool   | Whether any output was live **when the request arrived**.            |
| `liveOutputs` | number | How many outputs were live when the request arrived.                 |

Streams take a moment to start or stop, so `live` and `liveOutputs` describe the state *before* the request acted. To confirm the result, wait a few seconds and send `GetGoLiveState`.

## Hotkeys

The same actions are in **Settings → Hotkeys**:

- **Canvas Docks: Toggle Go Live / End Stream**: one key for both.
- **Canvas Docks: Go Live (all streams)** and **Canvas Docks: End Stream (all streams)**: separate keys.
