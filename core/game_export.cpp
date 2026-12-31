#include "game_export.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace il {
namespace {
namespace fs=std::filesystem;
bool present(const fs::path& p){return fs::symlink_status(p).type()!=fs::file_type::not_found;}
bool regular(const fs::path& p){return fs::is_regular_file(fs::symlink_status(p));}
bool directory(const fs::path& p){return fs::is_directory(fs::symlink_status(p));}
std::string lower(std::string s){
    for(auto& c:s)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
void writeBytes(const fs::path& p,std::string_view data){
    std::ofstream out(p,std::ios::binary|std::ios::trunc);
    if(!out)throw std::runtime_error("Cannot create export file");
    out.write(data.data(),static_cast<std::streamsize>(data.size()));out.close();
    if(!out)throw std::runtime_error("Cannot write export file");
}
std::string numbered(std::size_t number){
    std::ostringstream s;s<<std::setw(3)<<std::setfill('0')<<number;return s.str();
}
struct StagingDirectory{
    fs::path path;
    explicit StagingDirectory(const fs::path& parent){
        std::random_device rand;
        for(int attempt=0;attempt<32;++attempt){
            auto candidate=parent/(".il-export-"+std::to_string(rand())+"-"+std::to_string(rand()));
            if(fs::create_directory(candidate)){path=std::move(candidate);return;}
        }
        throw std::runtime_error("Cannot create export staging directory");
    }
    ~StagingDirectory(){if(!path.empty()){std::error_code error;fs::remove_all(path,error);}}
    StagingDirectory(const StagingDirectory&)=delete;
    StagingDirectory& operator=(const StagingDirectory&)=delete;
};
bool isInside(const fs::path& child,const fs::path& root){
    auto ci=child.begin(),ri=root.begin();
    for(;ri!=root.end();++ri,++ci){
        if(ci==child.end())return false;
#ifdef _WIN32
        if(lower(ci->u8string())!=lower(ri->u8string()))return false;
#else
        if(*ci!=*ri)return false;
#endif
    }
    return true;
}
const MapGrid& grid(const ProjectDocument& doc,MapId id){
    if(id==initialMapId)return doc.map;
    for(const auto& m:doc.maps)if(m.id==id)return m.grid;
    throw std::invalid_argument("Player start refers to a missing map");
}
void validateStart(const ProjectDocument& doc){
    if(!doc.playerStart)throw std::invalid_argument("Set the player start before exporting a game.");
    const auto start=*doc.playerStart;
    if(!landTerrain(grid(doc,start.map),mapProperties(doc,start.map),start.cell)||
       eventBlocks(doc.events,start.map,start.cell,GameState{})||
       Vehicles(doc.vehicles).occupied(start.map,start.cell,false))
        throw std::invalid_argument("The player start is blocked by terrain, an event or a vehicle.");
}
std::size_t copyRuntime(const fs::path& from,const fs::path& to){
    std::size_t count=0;
    // A dedicated runtime template contains DLLs, plugins and notices, never editor data.
    for(const auto& entry:fs::recursive_directory_iterator(from)){
        const auto relative=entry.path().lexically_relative(from);
        const auto basename=lower(entry.path().filename().u8string());
        const auto top=lower(relative.begin()->u8string());
        const auto status=entry.symlink_status();
        if(top=="saves"||top=="examples"||top=="runtime-template"||basename=="il_editor.exe"||
           lower(entry.path().extension().u8string())==".ilproject")
            throw std::invalid_argument("The runtime template contains editor or game data.");
        if(fs::is_directory(status)){fs::create_directory(to/relative);continue;}
        if(!fs::is_regular_file(status))throw std::invalid_argument("Unsupported entry in runtime template.");
        if(!fs::copy_file(entry.path(),to/relative))throw std::runtime_error("Cannot copy runtime component");
        ++count;
    }
    return count;
}
}
std::filesystem::path exportedSavePath(const fs::path& gameDirectory,std::size_t slot){
    if(slot>=3)throw std::invalid_argument("Invalid save slot");
    return gameDirectory/exportedSaveFolder/("slot"+std::to_string(slot+1)+".json");
}
GameExportResult exportWindowsGame(const ProjectDocument& doc,const fs::path& runtimeTemplate,const fs::path& destination){
    const auto encoded=encodeProject(doc); // validate all project references before touching the destination
    validateStart(doc);
    if(!directory(runtimeTemplate)||!regular(runtimeTemplate/exportedExecutable)||
       fs::file_size(runtimeTemplate/exportedExecutable)==0||!regular(runtimeTemplate/exportedTemplateMarker)||
       !directory(runtimeTemplate/"licenses")||!regular(runtimeTemplate/"licenses"/"DEPENDENCIES.md"))
        throw std::invalid_argument("Missing or incomplete Windows runtime template. Use a staged Windows build.");
    const auto marker=runtimeTemplate/exportedTemplateMarker;
    if(fs::file_size(marker)!=runtimeTemplateVersion.size())
        throw std::invalid_argument("Incompatible runtime template version");
    std::ifstream markerFile(marker,std::ios::binary);
    std::string version(static_cast<std::size_t>(fs::file_size(marker)),'\0');
    if(!markerFile.read(version.data(),static_cast<std::streamsize>(version.size()))||version!=runtimeTemplateVersion)
        throw std::invalid_argument("Incompatible runtime template version");
    if(destination.filename().empty()||destination.filename()=="."||destination.filename()=="..")
        throw std::invalid_argument("Choose a new game folder.");
    const auto target=fs::absolute(destination).lexically_normal();
    if(present(target))throw std::invalid_argument("The game folder already exists. Choose a new folder; existing games are never replaced.");
    if(!directory(target.parent_path()))throw std::invalid_argument("The destination parent directory does not exist.");
    const auto root=fs::canonical(runtimeTemplate);
    if(isInside(fs::canonical(target.parent_path())/target.filename(),root))
        throw std::invalid_argument("The game destination cannot be inside the runtime template.");
    StagingDirectory temp(target.parent_path());
    GameExportResult result;
    result.runtimeFiles=copyRuntime(root,temp.path);
    fs::create_directory(temp.path/exportedSaveFolder);
    // Keep the directory in ZIP/artifact transports that omit empty folders.
    writeBytes(temp.path/exportedSaveFolder/"README.txt","Three save slots are created here when you save the game.\r\n");
    writeBytes(temp.path/exportedProject,encoded);
    const auto artDirectory=temp.path/"licenses"/"art";
    if(present(artDirectory))throw std::invalid_argument("Reserved art license directory already exists in runtime template.");
    fs::create_directory(artDirectory);
    std::ostringstream credits;
    credits<<"Art credits for "<<doc.project.title<<"\n\n";
    for(std::size_t i=0;i<doc.artCredits.size();++i){
        const auto& c=doc.artCredits[i];
        const auto folder=numbered(i+1);
        const auto dir=artDirectory/folder;
        fs::create_directory(dir);
        credits<<"Library: "<<c.name<<"\nID: "<<c.id<<"\nAuthor: "<<c.author<<"\nLicense: "<<c.license
               <<"\nSource: "<<c.sourceUrl<<"\nOriginal archive SHA-256: "<<c.archiveHash<<"\n";
        for(std::size_t j=0;j<c.documents.size();++j){
            const auto& f=c.documents[j];
            // Numbered filenames are collision-free, including on Windows.
            const auto filename=numbered(j+1)+"-"+f.name;
            writeBytes(dir/fs::u8path(filename),f.bytes);
            credits<<"Document: "<<f.name<<" -> "<<folder<<"/"<<filename<<"\n";
            ++result.artLicenseFiles;
        }
        credits<<"\n";
    }
    writeBytes(artDirectory/"ART-CREDITS.txt",credits.str());
    writeBytes(temp.path/"PLAY.txt",
        "RPG Maker IL - Alpha Windows game\r\n\r\n"
        "Run Game.exe to start. Keep all files and folders together.\r\n"
        "Move with arrow keys or WASD; Enter/Space/Z interacts. Tab opens the menu.\r\n"
        "Save and load with F6/F7 in the menu. Saves are stored in saves/.\r\n"
        "See licenses/ for dependency notices and game art credits.\r\n"
        "This is a test export, not a verified public distribution or installer.\r\n");
    if(present(target))throw std::runtime_error("The game folder was created while exporting.");
    fs::rename(temp.path,target);temp.path.clear();
    return result;
}
}
