# CoBike

CoBike is a fork of [CoMaps](https://github.com/comaps/comaps). CoMaps is itself a fork of Organic Maps. I made this fork mainly for my own use.

## Why this fork

I added support for [BRouter](https://github.com/abrensch/brouter). BRouter is an offline routing engine for bicycles and other transport. CoMaps does not plan to add BRouter, so I added it here.

I also liked the multiple route alternatives that [Geovelo](https://www.geovelo.fr/) offers. Geovelo is an online cycling app that is not fully offline. It sometimes gives unsafe paths.

## Roadmap

See [ROADMAP.md](ROADMAP.md) for the planned features.

## Demo

<div style="display: flex; gap: 10px; flex-wrap: wrap;">
  <video src="https://github.com/user-attachments/assets/dc448887-67b9-46f4-a8dc-66ff8268c6a7" width="300" controls muted loop></video>
  <img src="https://github.com/user-attachments/assets/d713f863-bc02-499c-96ff-7b1a7ced4856" width="300" alt="Surface feature screenshot">
</div>

## Contributing

- Open an issue for an idea or bug.
- Send pull requests that do not relate to this fork to the [CoMaps upstream](https://github.com/comaps/comaps) repository instead.

## Building

See [docs/INSTALL.md](docs/INSTALL.md) for the build instructions.

To build the Android F-Droid release APK, run:

```bash
cd android
./gradlew assembleFdroidRelease
```

## License

The Apache License 2.0 applies to this project. See [LICENSE](LICENSE) and [NOTICE](NOTICE) for the full license text.
