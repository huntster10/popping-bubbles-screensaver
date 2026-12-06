# Turns shader.hlsl into shader_src.h so the shader is built into the .scr file.
src = open("shader.hlsl").read()
with open("shader_src.h", "w") as f:
    f.write("static const char g_shader[] =\n")
    for line in src.split("\n"):
        f.write('"' + line.replace("\\", "\\\\").replace('"', '\\"') + '\\n"\n')
    f.write(";\n")
