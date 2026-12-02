# TI-84 AI purchase list

Prepared 11-12-26 for US purchasing. Order the exact models linked below; quantities
refer to one calculator build. Prices, stock, shipping, and taxes are determined
at checkout. No orders have been placed.

## Main components

| Quantity | Exact item and purchase link | Selection / purpose |
| --- | --- | --- |
| 1 | [Texas Instruments TI-84 Plus, model TI-84PLUS — Walmart](https://www.walmart.com/ip/3136045) | Original monochrome, AAA-powered TI-84 Plus. Do not substitute CE, CE Python, C Silver Edition, or Evo. |
| 1 | [Seeed XIAO ESP32-S3 Sense, SKU 113991115 — Seeed](https://www.seeedstudio.com/XIAO-ESP32S3-Sense-p-5639.html) | Select **XIAO ESP32S3 Sense / Un-Soldered / 1pcs**. Includes the camera expansion board and antenna. |
| 1 | [OV5640 autofocus camera for XIAO ESP32S3 Sense, SKU 114993115 — Seeed](https://www.seeedstudio.com/OV5640-Camera-for-XIAO-ESP32S3-Sense-With-Heat-Sink-p-5739.html) | Buy alongside the Sense kit to ensure we receive the correct compatible OV5640. Skip only if the seller explicitly guarantees that exact camera in the kit. |
| 1 | [Tensility 053-0277R / CA-2203 — DigiKey](https://www.digikey.com/en/products/detail/tensility-international-corp/053-0277R/701164) | 2.5 mm stereo/TRS male plug to stripped/tinned wires, 6 ft. External calculator link test cable. |
| 1 | [Pololu Mini MOSFET Slide Switch, **LV**, item 2810](https://www.pololu.com/product/2810) | Compact slide power-switch module suitable for a single lithium cell. This replaces the generic switch in the earlier list. Select LV, not SV. Board is approximately 15.2 × 15.2 × 2.5 mm; mounting remains to be planned. |
| 1 | [JST-PH 2-pin male-header cable, 200 mm, Adafruit 3814](https://www.adafruit.com/product/3814) | Mates with the battery connector; provides wires for connecting to the XIAO battery pads. |

**Why a separate camera:** Seeed documents mixed OV3660/OV5640 kit shipments,
and DigiKey's 113991115 listing still specifies OV3660. The two-item Seeed order
avoids relying on which camera is bundled. The kit already includes an antenna;
no additional antenna is needed.
[Seeed camera transition](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/),
[DigiKey kit listing](https://www.digikey.com/en/products/detail/seeed-technology-co-ltd/113991115/18724504).

## Battery — measure before ordering

**Candidate:** 1× [Adafruit 1578, protected 3.7 V 500 mAh LiPo](https://www.adafruit.com/product/1578).

The vendor lists **29 × 36 × 4.75 mm**, with a JST-PH 2-pin connector and protection
circuitry. This would power the added XIAO, not replace the calculator's AAA cells.
Its [datasheet](https://cdn-shop.adafruit.com/product-files/1578/Datasheet.pdf) rates
maximum continuous discharge at 1C, equivalent to 500 mA; the completed camera/Wi-Fi
load still requires bench verification.

**Internal TI-84 Plus fit is not confirmed.** Neither this repository nor the sources
checked establish free internal clearance for this exact battery and the planned
electronics. Hold the battery order until the opened calculator has sufficient
space for those dimensions plus wiring, insulation, and mounting clearance. The
first prototype can run from the USB-C cable already owned.

## Assembly supplies

| Quantity | Exact item and purchase link |
| --- | --- |
| 3 lengths | [Adafruit 2051, 30 AWG silicone stranded wire](https://www.adafruit.com/product/2051) — one 2 m length each of red, black, and blue. |
| 1 | [SparkFun PRT-13268 Snappable Protoboard](https://www.sparkfun.com/sparkfun-snappable-protoboard.html) — break off only the small area needed. |
| 1 roll | [Adafruit 3057 polyimide/Kapton-type tape, 10 mm × 33 m](https://www.adafruit.com/product/3057). |
| 1 pack | [Adafruit 4559 heat-shrink assortment, 280 pieces](https://www.adafruit.com/product/4559). |
| 1 roll | [iFixit Tesa 61395 double-sided tape, 2 mm, IF317-072-2](https://www.ifixit.com/products/tesa-61395-tape?variant=40026630029415). |

## Missing tools and soldering supplies — buy or borrow

| Quantity | Exact item and purchase link |
| --- | --- |
| 1 | [Hakko FX600-05/P temperature-controlled soldering iron, 120 V US version](https://hakkousa.com/products/soldering/solder-pots/fx-600-soldering-iron.html) — includes the T18-B conical tip. |
| 1 | [Hakko 633-01 iron holder with 599B tip cleaner](https://hakkousa.com/products/sale/633-01-iron-holder-with-599b-tip-cleaner.html). |
| 1 spool | [Adafruit 1930 SAC305 lead-free solder, 0.5 mm, 50 g](https://www.adafruit.com/product/1930). |
| 1 | [Chip Quik CQ4LF no-clean flux pen, Adafruit 3468](https://www.adafruit.com/product/3468). |
| 1 | [Adafruit 4456 solder wick, 0.8 mm × 1.5 m](https://www.adafruit.com/product/4456). |
| 1 | [Hakko CHP170 flush cutters, Adafruit 152](https://www.adafruit.com/product/152). |
| 1 | [MZ101 helping hands with magnifying glass, Adafruit 291](https://www.adafruit.com/product/291) — covers both the holder and magnifier on the original checklist. |

## Already owned — no purchase needed

USB-C data cable; multimeter; precision screwdrivers; tweezers; 28–30 AWG wire
stripper; pin vise/drill bits/needle file; safety glasses; solder-fume extractor.
