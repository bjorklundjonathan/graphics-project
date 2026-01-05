#include "ShaderProgramManager.hpp"

#include "config.hpp"

#include "Log.h"
#include "opengl.hpp"
#include "various.hpp"

#include <type_traits>
#include <iostream>

ShaderProgramManager::~ShaderProgramManager()
{
	for (auto const& i : program_entries) {
		if (i.first != 0u) {
			glDeleteProgram(i.first);
			i.first = 0u;
		}
	}
}

void ShaderProgramManager::CreateAndRegisterProgram(char const* const program_name, ProgramData const& program_data, GLuint& program)
{
	program_entries.emplace_back(program, program_data);
	program_names.emplace_back(program_name);

	ProcessProgram(program_entries.size() - 1);
}

bool ShaderProgramManager::ReloadAllPrograms()
{
	bool encountered_failures = false;
	for (std::size_t i = 0; i < program_entries.size(); ++i) {
		auto& program = program_entries[i].first;
		if (program != 0u)
			glDeleteProgram(program);
		program = 0u;
		ProcessProgram(i);
		encountered_failures |= program == 0u;
	}

	return !encountered_failures;
}

void ShaderProgramManager::ProcessProgram(std::size_t const program_index)
{
	auto& program_entry = program_entries[program_index];
	auto& program = program_entry.first;
	auto const& program_data = program_entry.second;

	std::vector<GLuint> shaders;
	shaders.reserve(program_data.size());

	std::cerr << "before loop" << std::endl;

	for (auto const& i : program_data) {
		std::string const full_filename = config::shaders_path(i.second);
		auto const shader_source = utils::slurp_file(full_filename);
		if (shader_source.empty()) {
			LogError("Retrieval of shader '%s' failed; see previous message for details.", full_filename.c_str());
			return;
		}

		std::cerr << "before generate shader" << std::endl;

		GLuint shader = utils::opengl::shader::generate_shader(static_cast<std::underlying_type<ShaderType>::type>(i.first), shader_source);
		if (shader == 0u) {
			for (auto& shader : shaders)
				glDeleteShader(shader);
			LogError("Compilation of shader '%s' failed; see previous message for details.", full_filename.c_str());
			return;
		}

		std::cerr << "before push back" << std::endl;
		shaders.push_back(shader);
	}

	program = utils::opengl::shader::generate_program(shaders);
	utils::opengl::debug::nameObject(GL_PROGRAM, program, program_names[program_index]);

	for (auto& shader : shaders)
		glDeleteShader(shader);
}
