# Garden Text Medium

`text-medium.ttf` is a static, upright, 500-weight ASCII subset of IBM
Plex Sans Medium 3.005, not a synthetic bold or an edited Regular face.
It is used alongside the existing Garden Text Regular, which is unchanged.
Both faces use the SIL Open Font License 1.1 in `text-OFL.txt`.

Source: IBM/plex, release v6.4.2, commit
`242c4cccd37e87985a5337815c99b960ef13c65c`.

- [Original static TTF](https://raw.githubusercontent.com/IBM/plex/242c4cccd37e87985a5337815c99b960ef13c65c/IBM-Plex-Sans/fonts/complete/ttf/IBMPlexSans-Medium.ttf) —
  SHA-256 `331c8639d7598b2cde62a911a71db195e30cb655cd6bdf2e324a7e984955f907`.
- [Original license](https://raw.githubusercontent.com/IBM/plex/242c4cccd37e87985a5337815c99b960ef13c65c/LICENSE.txt) —
  SHA-256 `7e6b2818edbd8f6a01ae80641cc8f16a51080d08fb4e532be3a0b6f74adb07da`.
  Its license and copyright notice match the committed `text-OFL.txt`
  except for CRLF line endings and trailing whitespace.
- Subset SHA-256 `2a346b89dbc015e9fd587bc70d8dc12e53af01861583aa628d9055fbec211996`.

To reproduce the subset, download the original TTF and verify the checksum
above. Run the following with FontTools 4.61.1, from this directory, with
the downloaded `IBMPlexSans-Medium.ttf` in the same directory. This is a
one-time asset preparation step, not a build-time dependency.

```python
from fontTools.ttLib import TTFont
from fontTools.subset import Options, Subsetter

font = TTFont("IBMPlexSans-Medium.ttf", recalcTimestamp=False)
assert font["OS/2"].usWeightClass == 500
options = Options()
options.name_IDs = ["*"]
options.name_languages = ["*"]
options.name_legacy = True
subsetter = Subsetter(options=options)
subsetter.populate(unicodes=range(32, 127))
subsetter.subset(font)

# The OFL reserves "Plex"; give the derivative new primary font names.
renamed = {
    1: "Garden Text Medium",
    2: "Regular",
    3: "Garden Text Medium ASCII",
    4: "Garden Text Medium",
    6: "GardenText-Medium",
    16: "Garden Text",
    17: "Medium",
}
for name in font["name"].names:
    if name.nameID in renamed:
        name.string = renamed[name.nameID].encode(name.getEncoding())
font.save("text-medium.ttf")
```

All original copyright, author and license name records are retained.
The glyph subset covers exactly U+0020–U+007E (95 characters).
