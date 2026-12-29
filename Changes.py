#!/usr/bin/env python3
import pathlib
import shutil
import sys

RENDER_API_GL = pathlib.Path("src/platform/RenderAPI_GL.cpp")

ANCHOR = """    s_pspMeshBatchActive = false;
    glLoadMatrixf(s_pspBaseModelView);"""

REPLACEMENT = """    s_pspMeshBatchActive = false;
    if (s_pspMeshBatchBoundVbo != 0u)
    {
        PspVboProcs& procs = pspVboProcs();
        if (procs.bindBuffer != nullptr)
            procs.bindBuffer(GL_ARRAY_BUFFER_ARB, 0u);
        s_pspMeshBatchBoundVbo = 0u;
    }
    glLoadMatrixf(s_pspBaseModelView);"""

MARKER = "procs.bindBuffer(GL_ARRAY_BUFFER_ARB, 0u);"


def main() -> int:
    if not RENDER_API_GL.is_file():
        print(f"[err]  Missing target file: {RENDER_API_GL}", file=sys.stderr)
        return 1

    content = RENDER_API_GL.read_text(encoding="utf-8")
    if MARKER in content:
        print(f"[skip] {RENDER_API_GL} already unbinds GL_ARRAY_BUFFER_ARB")
        return 0

    count = content.count(ANCHOR)
    if count != 1:
        print(f"[err]  Expected 1 occurrence of anchor in {RENDER_API_GL}, found {count}", file=sys.stderr)
        return 1

    backup = RENDER_API_GL.with_suffix(RENDER_API_GL.suffix + ".vbo.bak")
    shutil.copy2(RENDER_API_GL, backup)
    RENDER_API_GL.write_text(content.replace(ANCHOR, REPLACEMENT, 1), encoding="utf-8")
    print(f"[ok]   Updated {RENDER_API_GL} (backup saved to {backup})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())