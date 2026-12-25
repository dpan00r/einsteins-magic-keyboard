# makes-sense

The model and decision rules of https://github.com/narasim-teja/makes-sense, under
Apache-2.0 (`LICENSE`, `NOTICE`).

- `engine/` and `keyboard/`: unchanged copies of `keyboard/makes_sense/firmware/engine`
  and `keyboard/makes_sense/firmware/keyboard` at commit
  `0323777fafacc0e22efd193ffc37a94ff419ca3c`. Do not edit them here.
- `data/student.bin` and `data/guard.bin`: from `packed/` of
  https://huggingface.co/makes-sense/keyboard-36kb at revision
  `50e26a5b8ea6beda3fa7fe54b02cf068ac9faff0`.
- `data/words.bin`: all 15,041 words of `packed/words.txt` from the same revision, packed
  in the `keyboard/` folder of the makes-sense repository with
  `python -m makes_sense.student.packed_words --words words.txt --out words.bin`.
- `data.c`, `include/` and `CMakeLists.txt` are part of this project.

Never define `KB_TRACE`: it reports the words that are typed.
