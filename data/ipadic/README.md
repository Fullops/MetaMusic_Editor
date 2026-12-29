# Diccionario ipadic para MeCab

En esta carpeta se colocan los archivos compilados de **ipadic 2.7.0** en UTF-8:

- `sys.dic`, `unk.dic`, `char.bin`, `matrix.bin`, `dicrc`

La aplicación los busca aquí (`data/ipadic` junto al ejecutable) o en el resto de
ubicaciones que prueba `AppPaths::dictionaryCandidates()`. También se puede indicar
otra carpeta en **Ajustes → Diccionario**.

Los archivos binarios generados no se versionan (ver `.gitignore`); se regeneran con:

```bash
bash scripts/build_ipadic.sh
```

Licencia: ver `COPYING` y `AUTHORS` (ipadic 2.7.0, condiciones tipo ICOT).
