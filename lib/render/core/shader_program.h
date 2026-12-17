#pragma once

#include <GLES2/gl2.h>

class ShaderProgram {
public:
  ShaderProgram() = default;
  ~ShaderProgram();

  ShaderProgram(const ShaderProgram&) = delete;
  ShaderProgram& operator=(const ShaderProgram&) = delete;

  ShaderProgram(ShaderProgram&& other) noexcept;
  ShaderProgram& operator=(ShaderProgram&& other) noexcept;

  void create(const char* vertexSource, const char* fragmentSource);
  void destroy();
  // Forget the GL name without deleting it. Used after a robust-context reset, when the
  // program is already invalid and no context is current to delete it from.
  void abandon() noexcept;

  bool isValid() const noexcept;
  GLuint id() const noexcept;

private:
  GLuint m_program = 0;
};

inline void drawUnitQuad(GLint posLoc, GLuint vbo = 0) {
  static constexpr GLfloat kUnitQuad[12] = {
      0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 1.0F, 1.0F, 0.0F, 1.0F, 1.0F,
  };
  const auto attr = static_cast<GLuint>(posLoc);
  if (vbo != 0) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glVertexAttribPointer(attr, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  } else {
    glVertexAttribPointer(attr, 2, GL_FLOAT, GL_FALSE, 0, kUnitQuad);
  }
  glEnableVertexAttribArray(attr);
  glDrawArrays(GL_TRIANGLES, 0, 6);
  glDisableVertexAttribArray(attr);
  if (vbo != 0) {
    glBindBuffer(GL_ARRAY_BUFFER, 0);
  }
}
