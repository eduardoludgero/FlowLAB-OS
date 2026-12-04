# FlowLAB Apps

This project contains various official FlowLAB apps. Some are usable day-to-day while others are simply feature showcases.

# Publishing

The apps are built and published by [FlowAPP Publisher](https://github.com/TactilityProject/TactilityAppPublisher), which is a git submodule in `FlowAPP_Publisher/`. Clone with `--recurse-submodules`, or run `git submodule update --init`.
`.github/workflows/main.yml` calls its reusable workflow. To run its tools locally, for example to bump versions or to check a branch:

```
python FlowAPP_Publisher/apppublisher.py bump patch
python FlowAPP_Publisher/apppublisher.py check-versions main
```

# License

Unless otherwise specified, the subprojects in the FlowLAB Apps project are available under the [GNU General Public License v3](Documentation/license-apps.md).
Some applications have a different license, which is specified by a `LICENSE` or `LICENSE.md` file in their folder.

The [Libraries](./Libraries) have their own license. Read more about licensing in [LICENSE.md](LICENSE.md).
