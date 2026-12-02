# Endian audit: GLideN64 (Wii U)

Generated from the working tree. Scope: GLideN64 sources built for Wii U. Excluded: GLideNHQ, GLideNUI (Qt), windows/, inc/ (third party headers), xxHash.

Invariant: see the comment block in `Source/3rdParty/mupen64plus-video-GLideN64/src/endian_rdram.h` and `Source/3rdParty/mupen64plus-video-GLideN64/src/endian_tmem.h`. Summary:
- RDRAM/DMEM byte, 16 bit element and 16 bit byte address XORs use RDRAM_BYTE_XOR, RDRAM_ELEM16_XOR, RDRAM_HALF_XOR (LE values 3, 1, 2; BE 0).
- TMEM logical byte/element/word XORs (odd line swaps) stay literal and are tagged, because the TMEM byte image is the same on both hosts.
- Typed TMEM 16 bit reads go through le16_to_host(); 32 bit texel decode goes through tmem_decode_32b_texel(); pixels are packed with le32_to_host().

## Decision table (current lines)

| File | Line | Decision |
|---|---|---|
| src/Textures.cpp | 43 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 125 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 178 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 258 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 297 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 304 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 311 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 321 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 331 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 341 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 351 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 358 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 365 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 372 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 379 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 384 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 389 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 394 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 399 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 404 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 409 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 414 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 419 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 429 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 439 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 448 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 457 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 463 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 469 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 475 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 481 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 486 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 491 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 496 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/Textures.cpp | 1342 | keep:  TMEM odd line selector (xorval), same bytes on both hosts |
| src/Textures.cpp | 1347 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/gSP.cpp | 350 | macro |
| src/gSP.cpp | 351 | macro |
| src/gSP.cpp | 352 | macro |
| src/gSP.cpp | 353 | macro |
| src/gSP.cpp | 354 | macro |
| src/gSP.cpp | 355 | macro |
| src/gSP.cpp | 356 | macro |
| src/gSP.cpp | 395 | macro |
| src/gSP.cpp | 396 | macro |
| src/gSP.cpp | 397 | macro |
| src/gSP.cpp | 398 | macro |
| src/gSP.cpp | 399 | macro |
| src/gSP.cpp | 417 | macro |
| src/gSP.cpp | 418 | macro |
| src/gSP.cpp | 419 | macro |
| src/gSP.cpp | 420 | macro |
| src/gSP.cpp | 421 | macro |
| src/gSP.cpp | 422 | macro |
| src/gSP.cpp | 423 | macro |
| src/gSP.cpp | 424 | macro |
| src/gSP.cpp | 425 | macro |
| src/gSP.cpp | 1230 | macro |
| src/gSP.cpp | 1412 | macro |
| src/gSP.cpp | 1413 | macro |
| src/gSP.cpp | 1414 | macro |
| src/gSP.cpp | 1416 | macro |
| src/gSP.cpp | 1417 | macro |
| src/gSP.cpp | 1418 | macro |
| src/gSP.cpp | 1419 | macro |
| src/gSP.cpp | 1464 | macro |
| src/gSP.cpp | 1465 | macro |
| src/gSP.cpp | 2009 | macro |
| src/gSP.cpp | 2015 | macro |
| src/convert.cpp | 106 | macro |
| src/convert.cpp | 109 | macro |
| src/convert.cpp | 119 | macro |
| src/convert.cpp | 141 | macro |
| src/RSP_LoadMatrix.cpp | 24 | macro |
| src/RSP_LoadMatrix.cpp | 25 | macro |
| src/RSP.cpp | 287 | macro |
| src/GraphicsDrawer.cpp | 1245 | macro |
| src/GraphicsDrawer.cpp | 1326 | macro |
| src/gDP.cpp | 201 | macro |
| src/gDP.cpp | 481 | keep:  TMEM odd line selector (xorval), same bytes on both hosts |
| src/gDP.cpp | 484 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/gDP.cpp | 622 | keep:  TMEM odd line selector (xorval), same bytes on both hosts |
| src/gDP.cpp | 625 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/gDP.cpp | 629 | keep:  TMEM logical index (odd line swap), same bytes on both hosts |
| src/gDP.cpp | 638 | keep:  TMEM element index for odd lines, same bytes on both hosts |
| src/gDP.cpp | 755 | macro |
| src/uCodes/F3DEX2.cpp | 19 | keep:  bit logic, G_MTX flag combination, not a memory swizzle |
| src/uCodes/ZSort.cpp | 105 | macro |
| src/uCodes/ZSort.cpp | 106 | macro |
| src/uCodes/ZSort.cpp | 108 | macro |
| src/uCodes/ZSort.cpp | 109 | macro |
| src/uCodes/ZSort.cpp | 110 | macro |
| src/uCodes/ZSort.cpp | 111 | macro |
| src/uCodes/ZSort.cpp | 117 | macro |
| src/uCodes/ZSort.cpp | 118 | macro |
| src/uCodes/ZSort.cpp | 120 | macro |
| src/uCodes/ZSort.cpp | 121 | macro |
| src/uCodes/ZSort.cpp | 203 | macro |
| src/uCodes/ZSort.cpp | 231 | macro |
| src/uCodes/ZSort.cpp | 232 | macro |
| src/uCodes/ZSort.cpp | 233 | macro |
| src/uCodes/ZSort.cpp | 238 | macro |
| src/uCodes/ZSort.cpp | 239 | macro |
| src/uCodes/ZSort.cpp | 240 | macro |
| src/uCodes/ZSort.cpp | 241 | macro |
| src/uCodes/ZSort.cpp | 242 | macro |
| src/uCodes/ZSort.cpp | 243 | macro |
| src/uCodes/ZSort.cpp | 248 | macro |
| src/uCodes/ZSort.cpp | 249 | macro |
| src/uCodes/ZSort.cpp | 250 | macro |
| src/uCodes/ZSort.cpp | 302 | macro |
| src/uCodes/ZSort.cpp | 303 | macro |
| src/uCodes/ZSort.cpp | 304 | macro |
| src/uCodes/ZSort.cpp | 323 | macro |
| src/uCodes/ZSort.cpp | 324 | macro |
| src/uCodes/ZSort.cpp | 325 | macro |
| src/uCodes/ZSort.cpp | 326 | macro |
| src/uCodes/ZSort.cpp | 328 | macro |
| src/uCodes/ZSort.cpp | 329 | macro |
| src/uCodes/ZSort.cpp | 330 | macro |
| src/uCodes/ZSort.cpp | 331 | macro |
| src/uCodes/ZSort.cpp | 332 | macro |
| src/uCodes/ZSort.cpp | 333 | macro |
| src/uCodes/ZSort.cpp | 399 | macro |
| src/uCodes/ZSort.cpp | 400 | macro |
| src/uCodes/ZSort.cpp | 401 | macro |
| src/uCodes/ZSort.cpp | 514 | macro |
| src/uCodes/ZSort.cpp | 515 | macro |
| src/uCodes/ZSort.cpp | 516 | macro |
| src/uCodes/ZSort.cpp | 517 | macro |
| src/uCodes/ZSort.cpp | 518 | macro |
| src/uCodes/ZSort.cpp | 519 | macro |
| src/uCodes/ZSort.cpp | 520 | macro |
| src/uCodes/ZSort.cpp | 521 | macro |
| src/uCodes/S2DEX.cpp | 310 | macro |
| src/uCodes/S2DEX.cpp | 311 | macro |
| src/uCodes/S2DEX.cpp | 313 | macro |
| src/uCodes/S2DEX.cpp | 314 | macro |
| src/uCodes/S2DEX.cpp | 355 | macro |
| src/uCodes/S2DEX.cpp | 356 | macro |
| src/uCodes/S2DEX.cpp | 357 | macro |
| src/uCodes/S2DEX.cpp | 358 | macro |
| src/uCodes/S2DEX.cpp | 359 | macro |
| src/uCodes/S2DEX.cpp | 369 | macro |
| src/uCodes/S2DEX.cpp | 370 | macro |
| src/uCodes/S2DEX.cpp | 371 | macro |
| src/uCodes/S2DEX.cpp | 1062 | macro |
| src/uCodes/S2DEX.cpp | 1385 | macro |
| src/uCodes/S2DEX.cpp | 1386 | macro |
| src/uCodes/S2DEX.cpp | 1387 | macro |
| src/uCodes/ZSortBOSS.cpp | 136 | macro |
| src/uCodes/ZSortBOSS.cpp | 137 | macro |
| src/uCodes/ZSortBOSS.cpp | 189 | macro |
| src/uCodes/ZSortBOSS.cpp | 190 | macro |
| src/uCodes/ZSortBOSS.cpp | 191 | macro |
| src/uCodes/ZSortBOSS.cpp | 192 | macro |
| src/uCodes/ZSortBOSS.cpp | 193 | macro |
| src/uCodes/ZSortBOSS.cpp | 194 | macro |
| src/uCodes/ZSortBOSS.cpp | 195 | macro |
| src/uCodes/ZSortBOSS.cpp | 196 | macro |
| src/uCodes/ZSortBOSS.cpp | 333 | macro |
| src/uCodes/ZSortBOSS.cpp | 334 | macro |
| src/uCodes/ZSortBOSS.cpp | 335 | macro |
| src/uCodes/ZSortBOSS.cpp | 400 | macro |
| src/uCodes/ZSortBOSS.cpp | 401 | macro |
| src/uCodes/ZSortBOSS.cpp | 403 | macro |
| src/uCodes/ZSortBOSS.cpp | 404 | macro |
| src/uCodes/ZSortBOSS.cpp | 405 | macro |
| src/uCodes/ZSortBOSS.cpp | 406 | macro |
| src/uCodes/ZSortBOSS.cpp | 412 | macro |
| src/uCodes/ZSortBOSS.cpp | 413 | macro |
| src/uCodes/ZSortBOSS.cpp | 415 | macro |
| src/uCodes/ZSortBOSS.cpp | 416 | macro |
| src/uCodes/ZSortBOSS.cpp | 542 | macro |
| src/uCodes/ZSortBOSS.cpp | 543 | macro |
| src/uCodes/ZSortBOSS.cpp | 544 | macro |
| src/uCodes/ZSortBOSS.cpp | 557 | macro |
| src/uCodes/ZSortBOSS.cpp | 558 | macro |
| src/uCodes/ZSortBOSS.cpp | 559 | macro |
| src/uCodes/ZSortBOSS.cpp | 560 | macro |
| src/uCodes/ZSortBOSS.cpp | 562 | macro |
| src/uCodes/ZSortBOSS.cpp | 563 | macro |
| src/uCodes/ZSortBOSS.cpp | 629 | macro |
| src/uCodes/ZSortBOSS.cpp | 630 | macro |
| src/uCodes/ZSortBOSS.cpp | 631 | macro |
| src/uCodes/ZSortBOSS.cpp | 633 | macro |
| src/uCodes/ZSortBOSS.cpp | 634 | macro |
| src/uCodes/ZSortBOSS.cpp | 635 | macro |
| src/uCodes/ZSortBOSS.cpp | 641 | macro |
| src/uCodes/ZSortBOSS.cpp | 642 | macro |
| src/uCodes/ZSortBOSS.cpp | 643 | macro |
| src/uCodes/ZSortBOSS.cpp | 672 | macro |
| src/uCodes/ZSortBOSS.cpp | 673 | macro |
| src/uCodes/ZSortBOSS.cpp | 685 | macro |
| src/uCodes/ZSortBOSS.cpp | 686 | macro |
| src/uCodes/ZSortBOSS.cpp | 688 | macro |
| src/uCodes/ZSortBOSS.cpp | 700 | macro |
| src/uCodes/ZSortBOSS.cpp | 716 | macro |
| src/uCodes/ZSortBOSS.cpp | 740 | macro |
| src/uCodes/ZSortBOSS.cpp | 741 | macro |
| src/uCodes/ZSortBOSS.cpp | 745 | macro |
| src/uCodes/ZSortBOSS.cpp | 761 | macro |
| src/uCodes/ZSortBOSS.cpp | 762 | macro |
| src/uCodes/ZSortBOSS.cpp | 763 | macro |
| src/uCodes/ZSortBOSS.cpp | 764 | macro |
| src/uCodes/ZSortBOSS.cpp | 789 | macro |
| src/uCodes/ZSortBOSS.cpp | 791 | macro |
| src/uCodes/ZSortBOSS.cpp | 792 | macro |
| src/uCodes/F3DFLX2.cpp | 19 | macro |
| src/uCodes/F3DFLX2.cpp | 20 | macro |
| src/uCodes/F3DFLX2.cpp | 21 | macro |
| src/uCodes/F3DFLX2.cpp | 22 | macro |
| src/uCodes/F3DFLX2.cpp | 23 | macro |
| src/uCodes/F3DFLX2.cpp | 24 | macro |
| src/uCodes/F5Rogue.cpp | 311 | macro |
| src/uCodes/F5Rogue.cpp | 314 | macro |
| src/uCodes/F5Rogue.cpp | 333 | macro |
| src/uCodes/F5Rogue.cpp | 336 | macro |
| src/uCodes/F5Rogue.cpp | 784 | macro |
| src/uCodes/F3DEX3.cpp | 328 | macro |
| src/uCodes/F3DEX3.cpp | 372 | keep:  bit logic, G_MTX flag combination, not a memory swizzle |
| src/uCodes/F5Indi_Naboo.cpp | 90 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 150 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 213 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 241 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 253 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 254 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 255 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 298 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 468 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 486 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 487 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 488 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 490 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 493 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 494 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 495 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 509 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 510 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 511 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 517 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 518 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 519 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 566 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 583 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 637 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 638 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 639 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 643 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 644 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 645 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 660 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 661 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 878 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 884 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 887 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 893 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1441 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1472 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1474 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1510 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1533 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1534 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1535 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1536 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1539 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1540 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1541 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1542 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1567 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1568 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1569 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1576 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1580 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1581 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1582 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1583 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1584 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1591 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1595 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1599 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1607 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1613 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1616 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1700 | keep:  bit logic, not a memory swizzle |
| src/uCodes/F5Indi_Naboo.cpp | 1809 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1810 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1823 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1824 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1833 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1888 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1889 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1890 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1922 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1923 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1924 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 1925 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 2127 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 2128 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 2129 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 2161 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 2162 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 2163 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 2164 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 2192 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 2217 | macro |
| src/uCodes/F5Indi_Naboo.cpp | 2330 | keep:  bit logic, not a memory swizzle |
| src/BufferCopy/RDRAMtoColorBuffer.cpp | 121 | keep:  element XOR passed in by the callers (RDRAM_ELEM16_XOR or 0) |
| src/BufferCopy/RDRAMtoColorBuffer.cpp | 155 | keep:  element XOR passed in by the callers (RDRAM_ELEM16_XOR or 0) |
| src/BufferCopy/RDRAMtoColorBuffer.cpp | 226 | macro |
| src/BufferCopy/RDRAMtoColorBuffer.cpp | 231 | macro |
| src/BufferCopy/WriteToRDRAM.h | 45 | keep:  element XOR passed in by the callers (RDRAM_BYTE_XOR, RDRAM_ELEM16_XOR or 0) |
| src/BufferCopy/WriteToRDRAM.h | 57 | keep:  element XOR passed in by the callers (RDRAM_BYTE_XOR, RDRAM_ELEM16_XOR or 0) |
| src/BufferCopy/ColorBufferToRDRAM.cpp | 222 | macro |
| src/BufferCopy/ColorBufferToRDRAM.cpp | 226 | macro |
| src/BufferCopy/ColorBufferToRDRAM.cpp | 282 | macro |
| src/DepthBufferRender/DepthBufferRender.cpp | 235 | macro |
| src/BufferCopy/DepthBufferToRDRAM.cpp | 260 | macro |
| src/Neon/RSP_LoadMatrixNeon.cpp | 49 | keep:  ARM NEON path, not built for Wii U (little endian only) |

## Changed texture, TMEM and boundary sites

- gDP.cpp: gDPLoadTile32b, gDPLoadBlock32 (4 stores each): tmem_store_halfword(); gDPLoadTLUT: tmem_store_palette_halfword(). LE identical (harness).
- Textures.cpp: Get16BitColor, TMEM u64 low halfword reads (TmemLine16), u16 src reads (le16_to_host), 32 bit texel decode (tmem_decode_32b_texel).
- PaletteTexture.cpp:91: swapword(le16_to_host()). LE identical.
- convert.h: RGBA5551/IA pixel packs via le32_to_host(); RGBA8888_RGBA4444 input via le32_to_host().
- convert.cpp: UnswapCopyWrap BE branch comment updated (copy is identity on both hosts).
- ColorBufferToRDRAM.cpp, DepthBufferToRDRAM.cpp, RDRAMtoColorBuffer.cpp: writeToRdram / copy element XOR arguments now macros.

## Not converted (outside scope or open)

- src/GraphicsDrawer.cpp:1245 pDst[...] = swapword(pSrc[x]) (texturedRectDepthBufferCopy): forbidden file for this task, needs a BE-aware form (see report).
- src/uCodes/ZSort.cpp:513-520 and ZSortBOSS: byte index XOR applied to halfword reads (upstream addressing looks suspect), converted by literal value, not re-verified on device.
- CRC files and GLideNUI bit logic: not memory swizzles, untagged by design.
- Neon/RSP_LoadMatrixNeon.cpp: ARM path, not built for Wii U.

## Display list, viewport and struct overlay audit (priority pass)

Fixed (LE behaviour unchanged, checked by the host harness against the pre-endian code):

| File | Lines | Before (BE wrong) | After |
|---|---|---|---|
| src/gSP.cpp | gSPViewport, 8 field reads | raw `*(s16*)&RDRAM[address + k]`, which only works on LE through the halfword XOR | `*(s16*)&RDRAM[(address + j) ^ RDRAM_HALF_XOR]` with j = 0..14 step 2. Identical for 4 byte aligned viewports (checked by `viewport_fields`). This is the likely cause of the empty frame: the viewport came out as 1403x1449. |
| src/GBI.h | Vertex, PDVertex, SWVertex, DKRTriangle, Light | LE field order (each 4 byte group reversed) | `#if defined(M64P_BIG_ENDIAN)` variants in N64 order (same field names). Checked by `overlay_*` cases. |
| src/gSP.cpp | gSPLoadCIVertexData, color bytes | `u8 *color = &RDRAM[base + ci]` (host byte, no swizzle) | `color[k] = RDRAM[((base + k) ^ 3) ^ RDRAM_BYTE_XOR]`, the same logical byte LE reads (macro algebra gives the LE expression exactly). Not covered by a host case (inside a large function). |
| src/Textures.cpp | I16/CI16IA/YUV and BG 8888 returns | LE-packed pixel returned numerically | `le32_to_host(...)`. Checked by the Wii U golden. |
| src/BufferCopy/RDRAMtoColorBuffer.cpp | RGBA16ToABGR32, RGBA32ToABGR32 | LE-packed pixel returned numerically | `le32_to_host(...)`. |
| src/GraphicsDrawer.cpp | texturedRectDepthBufferCopy (only) | `swapword(pSrc[x])` with a raw TMEM read | `tmem_copy_row_to_rdram16()` = `swapword(le16_to_host(src))`. LE identical. |

Checked and exempt:
- `RSP.cpp`, `gSP.cpp` command fetch (`*(u32*)&RDRAM[PC]`, w0/w1, nextCmd): RDRAM 32 bit words are numeric on both hosts (core guarantee), no conversion.
- `gSPViewport` field values after the fix: numeric N64 halfwords on both hosts.
- `gDP` fill color, scissor, color/texture image, combine: numeric command words (`w0`/`w1`), host independent.
- `RSP.cpp:265` (`RDRAM[0x007FFFFF]`): Windows-only RDRAM size probe, not built for Wii U.
- `ColorBufferToRDRAM::_RGBAtoRGBA16/_RGBAtoRGBA32`: read the pixel through the `RGBA` union byte fields (memory order) and return numeric N64 values. Exempt.

Open (not changed in this pass):
- `src/uCodes/F5Indi_Naboo.cpp`, `F5Rogue.cpp`, `ZSort*.cpp` byte pointers (`u8 *data = DMEM + ...`, `texbase`, `addr`) indexed with `[i]` without a swizzle: LE behaviour is the host order, so BE differs. Not in the display list path, needs the same review as the converted sites.
- `src/GraphicsDrawer.cpp:1276-1277` (`texaddr`, `fbaddr` byte pointers) and `GraphicsDrawer.cpp:~1326` (`src[i << 2] & 0x100` on a TMEM halfword, not le16-converted): outside the function allowed for this pass; need the same treatment.

ZSort viewport (`uCodes/ZSort.cpp` ~513-520, `ZSortBOSS` viewport): `a = addr >> 1` is an element index, and the lines read `*(s16*)&RDRAM[(a + k) ^ RDRAM_ELEM16_XOR]`, mixing a byte access with an element index. The neighbouring `fm`/`fo` lines use the element form `((s16*)RDRAM)[(a + k) ^ ...]`. This is an upstream addressing bug. LE behaviour is kept identical (the literal XOR is the LE value); on BE the value differs from LE for this viewport path. Fix recommended (element form), but it changes LE output, so it is not done in this pass.
