# Dist archives

The distributable archives are too large to copy through the Origin MCP blob
cap (256 KiB) used for this import into `cursor-projects`.

On Origin repo `fulton-shannon/fin-pulse` (commit `96a81679082b0f82d40d7cba08734eb8c220f216`), see:

- `dist/ridgeway_auto_pro.zip` (~313 KiB)
- `dist/ridgeway_auto_pro.tar.gz` (~298 KiB)

Also omitted here (same size limit): `data/market.dat` (~3.5 MiB). Regenerate with:

```bash
make data
```

(requires building `tools/gen_market_data` from this tree).
