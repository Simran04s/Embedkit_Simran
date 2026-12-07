# EmbedKit – Embedded C Utility Library

**Name:** Simran Sayyed

## Module: UART Frame Parser

A UART frame parser implemented in C using a byte-by-byte state machine. It supports frame validation, XOR checksum verification, configurable inter-byte timeout, and parser recovery.

## Requirements
- C99
- GCC compiler
- Standard C libraries only

## Build Instructions

Compile using:

```bash
gcc -Wall -std=c99 uart_parser.c -o uart_parser
```

Run on Windows:

```powershell
.\uart_parser.exe
```

Run on Linux/macOS:

```bash
./uart_parser
```

## Test Cases
1. Clean valid frame
2. Timeout during a partial frame and recovery
3. Two valid frames back-to-back
4. Timeout disabled

## Note
The checksum is calculated using XOR of CMD, LEN, and all payload bytes. The arithmetic example in the supplied assignment appears inconsistent: for CMD `0x01`, LEN `0x03`, and payload `10 20 30`, the XOR result is `0x02`, not `0x22`. The implementation follows the stated XOR algorithm.
