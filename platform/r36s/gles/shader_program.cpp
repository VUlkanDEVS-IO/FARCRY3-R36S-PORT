#include "shader_program.h"
#include <limits>
#include <string>
#include <functional>

namespace rex::graphics::gles {
namespace {
size_t HashCombine(size_t seed, uint64_t value) noexcept {
  return seed ^ (std::hash<uint64_t>{}(value) + size_t(0x9E3779B97F4A7C15ull) +
                 (seed << 6) + (seed >> 2));
}
const char* StageName(GLenum stage) {
  return stage == GL_VERTEX_SHADER ? "vertex" :
         stage == GL_FRAGMENT_SHADER ? "fragment" : "unknown";
}
std::string OrFallback(std::string log, const char* fallback) {
  return log.empty() ? std::string(fallback) : std::move(log);
}
}  // namespace

size_t GlesProgramKeyHash::operator()(const GlesProgramKey& key) const noexcept {
  size_t value = 0;
  value = HashCombine(value, key.vertex_ucode_hash);
  value = HashCombine(value, key.vertex_modification);
  value = HashCombine(value, key.pixel_ucode_hash);
  value = HashCombine(value, key.pixel_modification);
  return value;
}

std::string GlesShaderProgramCache::GetShaderLog(GLuint shader) {
  GLint length = 0;
  glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
  if (length <= 1) return {};
  std::string log(static_cast<size_t>(length), '\0');
  GLsizei written = 0;
  glGetShaderInfoLog(shader, length, &written, log.data());
  if (written >= 0 && written < length) log.resize(static_cast<size_t>(written));
  return log;
}

std::string GlesShaderProgramCache::GetProgramLog(GLuint program) {
  GLint length = 0;
  glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
  if (length <= 1) return {};
  std::string log(static_cast<size_t>(length), '\0');
  GLsizei written = 0;
  glGetProgramInfoLog(program, length, &written, log.data());
  if (written >= 0 && written < length) log.resize(static_cast<size_t>(written));
  return log;
}

bool GlesShaderProgramCache::CompileStage(GLenum stage, const std::string& source,
                                          GLuint& shader_out, std::string& diagnostic) {
  shader_out = 0;
  diagnostic.clear();
  if (source.empty()) {
    diagnostic = std::string(StageName(stage)) + " GLSL ES source is empty";
    return false;
  }
  if (source.size() > static_cast<size_t>(std::numeric_limits<GLint>::max())) {
    diagnostic = std::string(StageName(stage)) + " GLSL ES source exceeds GLint limits";
    return false;
  }
  const GLuint shader = glCreateShader(stage);
  if (!shader) {
    diagnostic = std::string("glCreateShader failed for ") + StageName(stage) + " stage";
    return false;
  }
  const GLchar* data = source.data();
  const GLint length = static_cast<GLint>(source.size());
  glShaderSource(shader, 1, &data, &length);
  glCompileShader(shader);
  GLint status = GL_FALSE;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
  if (status != GL_TRUE) {
    diagnostic = std::string(StageName(stage)) + " GLSL ES compilation failed: " +
                 OrFallback(GetShaderLog(shader), "driver returned no compiler log");
    glDeleteShader(shader);
    return false;
  }
  shader_out = shader;
  return true;
}

bool GlesShaderProgramCache::GetOrCreate(const GlesProgramKey& key,
                                         const GlesTranslatedShader& vertex_shader,
                                         const GlesTranslatedShader& pixel_shader,
                                         GLuint& program_out, std::string& diagnostic) {
  program_out = 0;
  diagnostic.clear();
  const auto found = programs_.find(key);
  if (found != programs_.end()) {
    program_out = found->second;
    return true;
  }
  if (!glGetString(GL_VERSION)) {
    diagnostic = "No current GLES context while creating a translated shader program";
    return false;
  }

  GLuint vertex = 0;
  if (!CompileStage(GL_VERTEX_SHADER, vertex_shader.source, vertex, diagnostic)) return false;
  GLuint pixel = 0;
  if (!CompileStage(GL_FRAGMENT_SHADER, pixel_shader.source, pixel, diagnostic)) {
    glDeleteShader(vertex);
    return false;
  }

  const GLuint program = glCreateProgram();
  if (!program) {
    glDeleteShader(vertex);
    glDeleteShader(pixel);
    diagnostic = "glCreateProgram failed";
    return false;
  }
  glAttachShader(program, vertex);
  glAttachShader(program, pixel);
  glLinkProgram(program);

  GLint link_status = GL_FALSE;
  glGetProgramiv(program, GL_LINK_STATUS, &link_status);
  glDetachShader(program, vertex);
  glDetachShader(program, pixel);
  glDeleteShader(vertex);
  glDeleteShader(pixel);

  if (link_status != GL_TRUE) {
    diagnostic = "GLES shader program link failed: " +
                 OrFallback(GetProgramLog(program), "driver returned no linker log");
    glDeleteProgram(program);
    return false;
  }
  const GLenum error = glGetError();
  if (error != GL_NO_ERROR) {
    diagnostic = "GLES shader program creation left GL error " +
                 std::to_string(static_cast<unsigned int>(error));
    glDeleteProgram(program);
    return false;
  }

  const auto [it, inserted] = programs_.emplace(key, program);
  if (!inserted) {
    glDeleteProgram(program);
    program_out = it->second;
    return true;
  }
  program_out = program;
  return true;
}

void GlesShaderProgramCache::Clear() {
  for (const auto& entry : programs_) {
    if (entry.second) glDeleteProgram(entry.second);
  }
  programs_.clear();
}
}  // namespace rex::graphics::gles
