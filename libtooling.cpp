#include "libtooling.h"

#include <clang/Frontend/FrontendActions.h>
#include <clang/Tooling/CommonOptionsParser.h>
#include <clang/Tooling/Tooling.h>
#include <llvm/Support/CommandLine.h>

struct Libtooling::Data {
	std::unique_ptr<clang::tooling::CompilationDatabase> db;
};

Libtooling::Libtooling(const std::filesystem::path &source_directory, const std::filesystem::path &compile_commands_json) {
	std::string error;
	bimpl->db = clang::tooling::CompilationDatabase::loadFromDirectory(source_directory.string(), error);
	if (not bimpl->db) {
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
	clang::tooling::ClangTool tool(*bimpl->db, bimpl->db->getAllFiles());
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

std::map<std::string /*mangled_name*/, Libtooling::Symbol_Location> &Libtooling::get_locations() {
	//TODO
	static std::map<std::string /*mangled_name*/, Libtooling::Symbol_Location> locations;
	return locations;
}

#include "bimpl.impl"

template struct Bimpl<Libtooling::Data, Libtooling::data_pimpl_info>;
