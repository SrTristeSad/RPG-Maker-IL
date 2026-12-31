#include "game_export.hpp"
#include "save_game.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>

namespace fs=std::filesystem;
#define CHECK(e) do {if(!(e))throw std::runtime_error("Export test failed on line "+std::to_string(__LINE__));}while(false)
namespace {
struct Temp{
    fs::path path;
    Temp(){
        std::random_device rand;
        for(int i=0;i<32;++i){
            path=fs::temp_directory_path()/("il-export-test-"+std::to_string(rand())+"-"+std::to_string(rand()));
            if(fs::create_directory(path))return;
        }
        throw std::runtime_error("Could not create test directory");
    }
    ~Temp(){std::error_code error;fs::remove_all(path,error);}
};
void put(const fs::path& path,std::string_view bytes){
    std::ofstream f(path,std::ios::binary);f.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));f.close();CHECK(f);
}
std::string get(const fs::path& path){
    std::ifstream f(path,std::ios::binary);CHECK(f);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
template<class F> bool rejects(F f){try{f();return false;}catch(const std::exception&){return true;}}
}
int main(int argc,char** argv){
    try{
        CHECK(argc==2);
        const auto doc=il::loadProject(fs::u8path(argv[1]));
        Temp temp;
        const auto runtime=temp.path/"template",target=temp.path/fs::u8path(u8"Game with spaces - \u00c1gua");
        fs::create_directory(runtime);fs::create_directory(runtime/"platforms");fs::create_directory(runtime/"licenses");
        put(runtime/il::exportedExecutable,"fake test executable (not launched)");
        put(runtime/il::exportedTemplateMarker,il::runtimeTemplateVersion);
        put(runtime/"SDL3.dll","test dll");put(runtime/"platforms"/"qwindows.dll","test plugin");
        put(runtime/"licenses"/"DEPENDENCIES.md","test dependency notice");
        CHECK(rejects([&]{il::exportWindowsGame(doc,runtime,runtime/"new-game");}));
        CHECK(!fs::exists(runtime/"new-game"));
        put(runtime/"il_editor.exe","editor");
        CHECK(rejects([&]{il::exportWindowsGame(doc,runtime,target);}));
        CHECK(!fs::exists(target));
        fs::remove(runtime/"il_editor.exe");
        auto invalid=doc;invalid.playerStart.reset();
        CHECK(rejects([&]{il::exportWindowsGame(invalid,runtime,target);}));
        invalid=doc;invalid.playerStart=il::PlayerStart{3,{0,0}};
        CHECK(rejects([&]{il::exportWindowsGame(invalid,runtime,target);}));
        put(runtime/il::exportedTemplateMarker,"wrong version");
        CHECK(rejects([&]{il::exportWindowsGame(doc,runtime,target);}));
        put(runtime/il::exportedTemplateMarker,il::runtimeTemplateVersion);
        const auto report=il::exportWindowsGame(doc,runtime,target);
        CHECK(report.runtimeFiles==5&&report.artLicenseFiles==8);
        CHECK(get(target/il::exportedExecutable)==get(runtime/il::exportedExecutable));
        CHECK(get(target/"platforms"/"qwindows.dll")=="test plugin");
        CHECK(get(target/"licenses"/"DEPENDENCIES.md")=="test dependency notice");
        CHECK(!fs::exists(target/"il_editor.exe")&&!fs::exists(target/"examples"));
        CHECK(fs::is_regular_file(target/"saves"/"README.txt"));
        for(std::size_t i=0;i<3;++i)CHECK(!fs::exists(il::exportedSavePath(target,i)));
        CHECK(get(target/"licenses"/"art"/"001"/"001-CREDITOS.md")==doc.artCredits[0].documents[0].bytes);
        CHECK(get(target/"licenses"/"art"/"004"/"002-License.txt")==doc.artCredits[3].documents[1].bytes);
        const auto index=get(target/"licenses"/"art"/"ART-CREDITS.txt");
        for(const auto& credit:doc.artCredits){CHECK(index.find(credit.archiveHash)!=std::string::npos&&index.find(credit.sourceUrl)!=std::string::npos);}
        const auto exported=il::loadProject(target/il::exportedProject);
        CHECK(il::encodeProject(exported)==il::encodeProject(doc));
        CHECK(exported.playerStart);
        il::Player player(exported.playerStart->cell);
        auto party=il::createParty(exported.database,il::initialParty(exported));
        party.changeGold(55);
        const auto save=il::exportedSavePath(target,0);
        il::writeSave(save,exported,il::captureGame(exported,player,exported.playerStart->map,party,il::GameState{}));
        CHECK(il::readSave(save,exported).party.gold==55);
        CHECK(!fs::exists(il::exportedSavePath(target,1)));
        CHECK(rejects([&]{il::exportedSavePath(target,3);}));
        const auto original=get(target/il::exportedProject);
        CHECK(rejects([&]{il::exportWindowsGame(doc,runtime,target);}));
        CHECK(get(target/il::exportedProject)==original&&il::readSave(save,exported).party.gold==55);
        // Failed exports left no staging directories next to either game.
        for(const auto& e:fs::directory_iterator(temp.path))CHECK(e.path()==target||e.path()==runtime);
        std::cout<<"Standalone game export, asset credits, save isolation and rollback passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
