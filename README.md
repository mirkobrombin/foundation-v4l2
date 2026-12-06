# v4l2

Hardware video encoders and decoders through Video4Linux memory-to-memory codecs, for Foundation
programs. A codec takes 32-bit pixels, blue first, and gives back coded frames, or takes coded
frames and gives back pixels; the device is opened, its buffers mapped and its queues driven here.

- `Find` lists the codecs among the `video` nodes of a directory, encoders or decoders, one
  `Codec` per coded format, best first: H.264, HEVC, VP8, then FWHT, the format of the kernel's
  test codec. A codec counts only when it takes or gives NV12, two-plane NV12 or XR24.
- `NewEncoder` feeds an encoder in the first of those raw formats it takes, `NewEncoderFor` in a
  given one. `Encode` returns the coded frame of one picture, or nothing while the codec holds it
  back. A codec that pads the picture is told to crop it. `ForceKeyFrame` makes the next frame a
  key frame.
- `NewDecoder` opens a decoder; `Decode` takes one coded frame and returns a picture, or nothing
  while the codec has none ready. The capture queue is set up when the codec reports the size of
  the stream, and again whenever it changes.
- `ToNV12` and `FromNV12` convert between pixels and NV12 planes with the BT.601 integer
  formulas.

## Codecs behind a helper program

Some codecs are reached only through a vendor library that cannot be loaded into the program.
`FindProxy` and `FindAll` reach them through a helper program started for each codec, which
opens the node it is given and answers requests on its standard input and output. Every number
is a little-endian 32-bit word unless said otherwise, and every request is answered first with a
status word, zero or an error number:

| Request | Words after it | Answer after the status |
| --- | --- | --- |
| 1 open | length, path | |
| 2 control | request as 64 bits, length, structure, length, planes | structure, planes |
| 3 map | offset, length | |
| 4 write | offset, length, bytes | |
| 5 read | offset, length | bytes |
| 6 poll | events, milliseconds | (the status word holds the events that came) |
| 7 close | | |
| 8 unmap | offset | |

A control request whose buffer carries planes sends the array of planes after the structure; the
helper points the buffer at its own copy. Mapped memory lives in the helper: buffers going to the
codec are written before they are queued, and buffers coming back are read after they are taken.

## Use

```
dependency v4l2 ^0.1.1 registry foundation
```

```foundation
import v4l2

fn firstEncoder() String {
    var found = v4l2.Find("/dev", true)
    match found.Dequeue() {
        Some(codec): v4l2.Name(codec.Format) + " on " + codec.Path
        None: v4l2.NoDevice()
    }
}
```

The tests run a codec emulated by `tests/fake-codec`, a helper written in Python.

## License

MIT OR Apache-2.0.
