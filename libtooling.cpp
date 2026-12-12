#include "libtooling.h"

#include <clang/Frontend/FrontendActions.h>
#include <clang/Tooling/CommonOptionsParser.h>
#include <clang/Tooling/Tooling.h>
#include <llvm/Support/CommandLine.h>

struct Libtooling::Pimpl {
	std::unique_ptr<clang::tooling::CompilationDatabase> db;
};

Libtooling::Libtooling(const std::filesystem::path &source_directory, const std::filesystem::path &compile_commands_json)
	: pimpl{std::make_unique<Libtooling::Pimpl>()} {
	std::string error;
	pimpl->db = clang::tooling::CompilationDatabase::loadFromDirectory(source_directory.string(), error);
	if (not pimpl->db) {
		//TODO: Use alternative methods, like generating a compile_commands.json via cmake or bear
		//TODO: See if there is a build directory nearby with a compile_commands.json
		throw Failed_Loading_Project_Exception{""};
	}

	//auto ExpectedParser = clang::tooling::CommonOptionsParser::create(argc, argv, MyToolCategory);
	//if (!ExpectedParser) {
	//	llvm::errs() << toString(ExpectedParser.takeError());
	//	return 1;
	//}
	//CommonOptionsParser& OptionsParser = ExpectedParser.get();
	clang::tooling::ClangTool tool(*pimpl->db, pimpl->db->getAllFiles());
	switch (tool.run(clang::tooling::newFrontendActionFactory<clang::SyntaxOnlyAction>().get())) {
		case 0: //success
			break;
		case 1: //error
			throw std::runtime_error{"Failed running clang tool, invalid result"};
		case 2: //some files were skipped
			//TODO: Handle this
			break;
		default: //invalid result
			throw std::runtime_error{"Failed running clang tool, invalid result"};
	}

	//clang::ASTDeclListAction a;
}

Libtooling::Libtooling(Libtooling &&) = default;

Libtooling &Libtooling::operator=(Libtooling &&) = default;

Libtooling::~Libtooling() = default;

std::map<std::string /*mangled_name*/, Libtooling::Symbol_Location> &Libtooling::get_locations() {
	//TODO
	static std::map<std::string /*mangled_name*/, Libtooling::Symbol_Location> locations;
	return locations;
}
