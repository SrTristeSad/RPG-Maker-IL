#include "asset_library_dialog.hpp"
#include "asset_library.hpp"
#include "project_io.hpp"
#include <QComboBox>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <stdexcept>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <QVariant>
#include <exception>
#include <utility>

namespace il {
namespace {
QString display(const std::string& s){return QString::fromUtf8(s.data(),static_cast<qsizetype>(s.size()));}
std::filesystem::path native(const QString& s) {
#ifdef Q_OS_WIN
    return std::filesystem::path(s.toStdWString());
#else
    const auto utf8=s.toUtf8();return std::filesystem::u8path(utf8.constData(),utf8.constData()+utf8.size());
#endif
}
QString typeName(ArtType t) {
    switch(t) {
    case ArtType::Tileset:return "Tileset";
    case ArtType::Character:return "Character";
    case ArtType::Picture:return "Picture / portrait";
    case ArtType::Iconset:return "Iconset";
    case ArtType::Windowskin:return "Windowskin";
    case ArtType::Enemy:return "Enemy";
    case ArtType::Animation:return "Animation";
    }
    return {};
}
QString creditsText(const std::vector<ArtCredit>& credits) {
    QString text;
    for(const auto& c:credits) {
        text+=display(c.name)+"\n"+display(c.author)+" — "+display(c.license)+"\n"+display(c.sourceUrl)+"\n";
        for(const auto& doc:c.documents)text+="\n--- "+display(doc.name)+" ---\n"+display(doc.bytes)+"\n";
        text+="\n";
    }
    return text.isEmpty()?QString("No imported library credits yet."):text;
}
void showCredits(QWidget* parent,const std::vector<ArtCredit>& credits) {
    QDialog dialog(parent);dialog.setWindowTitle("Art library credits");dialog.resize(720,500);
    auto* layout=new QVBoxLayout(&dialog);
    auto* text=new QPlainTextEdit(creditsText(credits),&dialog);text->setReadOnly(true);layout->addWidget(text);
    auto* close=new QDialogButtonBox(QDialogButtonBox::Close,&dialog);layout->addWidget(close);
    QObject::connect(close,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);dialog.exec();
}
}
bool editArtLibraries(QWidget* parent,ProjectDocument& staged,TilesetId profile) {
    QDialog dialog(parent);dialog.setWindowTitle("Art Libraries — "+display(tilesetName(staged,profile)));dialog.resize(920,620);
    auto* layout=new QVBoxLayout(&dialog);
    auto* top=new QHBoxLayout();
    auto* choose=new QPushButton("Open extracted library folder...",&dialog);
    auto* folderLabel=new QLabel("No folder selected",&dialog);folderLabel->setWordWrap(true);folderLabel->setTextFormat(Qt::PlainText);
    top->addWidget(choose);top->addWidget(folderLabel,1);layout->addLayout(top);
    auto* controls=new QHBoxLayout();
    auto* librarySelect=new QComboBox(&dialog);
    auto* typeSelect=new QComboBox(&dialog);typeSelect->addItem("All types",-1);
    for(int i=0;i<=static_cast<int>(ArtType::Animation);++i)typeSelect->addItem(typeName(static_cast<ArtType>(i)),i);
    auto* search=new QLineEdit(&dialog);search->setPlaceholderText("Search assets...");
    controls->addWidget(librarySelect,2);controls->addWidget(typeSelect);controls->addWidget(search,2);layout->addLayout(controls);
    auto* middle=new QHBoxLayout();
    auto* list=new QListWidget(&dialog);middle->addWidget(list,2);
    auto* right=new QVBoxLayout();
    auto* preview=new QLabel("Select an asset",&dialog);preview->setFixedSize(360,330);preview->setAlignment(Qt::AlignCenter);
    preview->setFrameShape(QFrame::StyledPanel);right->addWidget(preview);
    auto* info=new QLabel(&dialog);info->setWordWrap(true);info->setTextFormat(Qt::PlainText);right->addWidget(info);
    auto* destination=new QComboBox(&dialog);auto* form=new QFormLayout();form->addRow("Import to",destination);right->addLayout(form);
    auto* presets=new QCheckBox("Apply recommended collision / navigation settings",&dialog);
    presets->setToolTip("Affects only the listed tiles in this map's tileset profile. Keeps terrain tags and other attributes.");
    presets->setVisible(false);right->addWidget(presets);
    auto* add=new QPushButton("Import selected asset",&dialog);add->setEnabled(false);right->addWidget(add);
    auto* license=new QPushButton("View selected library license",&dialog);license->setEnabled(false);right->addWidget(license);
    right->addStretch();middle->addLayout(right);layout->addLayout(middle,1);
    auto* hint=new QLabel("Import only what the project needs. Existing tiles keep their IDs; replacing a sheet changes their appearance.",&dialog);
    hint->setWordWrap(true);layout->addWidget(hint);
    auto* bottom=new QHBoxLayout();auto* projectCredits=new QPushButton("Project credits",&dialog);bottom->addWidget(projectCredits);bottom->addStretch();
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);bottom->addWidget(buttons);layout->addLayout(bottom);
    buttons->button(QDialogButtonBox::Ok)->setText("Apply imports");buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    std::vector<ArtLibrary> libraries;
    std::vector<std::pair<ArtTarget,int>> targets;
    std::string selectedBytes;
    bool changed=false;
    QSettings settings("RPG Maker IL","Editor");
    const auto currentLibrary=[&]()->const ArtLibrary*{
        const int i=librarySelect->currentIndex();return i>=0&&static_cast<std::size_t>(i)<libraries.size()?&libraries[i]:nullptr;
    };
    const auto currentAsset=[&]()->const ArtAsset*{
        const auto* lib=currentLibrary();const auto* item=list->currentItem();
        if(!lib||!item)return nullptr;
        const int i=item->data(Qt::UserRole).toInt();return i>=0&&static_cast<std::size_t>(i)<lib->assets.size()?&lib->assets[i]:nullptr;
    };
    const auto updatePresets=[&]{
        const auto* a=currentAsset();const int idx=destination->currentIndex();
        const bool enabled=a&&a->type==ArtType::Tileset&&!a->collisionPresets.empty()&&idx>=0&&static_cast<std::size_t>(idx)<targets.size();
        presets->setVisible(enabled);presets->setChecked(false);
        if(!enabled)return;
        const int dest=targets[idx].second;
        if(!tilesetSheets(staged,profile)[dest].empty())return;
        for(const auto& p:a->collisionPresets)
            if(tilesetProperties(staged,profile).flags(artPresetTileId(*a,dest,p.index)))return;
        presets->setChecked(true);
    };
    const auto updateSelection=[&]{
        selectedBytes.clear();targets.clear();destination->clear();presets->setVisible(false);preview->clear();preview->setText("Select an asset");info->clear();add->setEnabled(false);
        const auto* lib=currentLibrary();const auto* a=currentAsset();license->setEnabled(lib!=nullptr);
        if(!lib||!a)return;
        info->setText(QString("%1 × %2 | %3\n%4 — %5").arg(a->width).arg(a->height).arg(typeName(a->type)).arg(display(lib->credit.author)).arg(display(lib->credit.license)));
        try {
            selectedBytes=readArtAsset(*lib,*a);
            const auto image=QImage::fromData(reinterpret_cast<const uchar*>(selectedBytes.data()),static_cast<int>(selectedBytes.size()),"PNG");
            if(image.isNull()||image.width()!=a->width||image.height()!=a->height)throw std::invalid_argument("Cannot decode asset PNG");
            preview->setPixmap(QPixmap::fromImage(image.scaled(preview->size(),Qt::KeepAspectRatio,Qt::FastTransformation)));
            auto option=[&](const QString& label,ArtTarget target,int id=0){destination->addItem(label);targets.emplace_back(target,id);};
            switch(a->type) {
            case ArtType::Tileset:
                for(int i:artTilesetDestinations(a->slot)) {
                    const auto label=i<4?QString(QChar(static_cast<char16_t>('B'+i))):display(a->slot);
                    option(QString("Tileset %1%2").arg(label).arg(tilesetSheets(staged,profile)[i].empty()?" (empty)":" (occupied)"),ArtTarget::Tileset,i);
                }
                break;
            case ArtType::Character:
                option("Player sprite",ArtTarget::Player);
                for(const auto& a:staged.database.actors)option(QString("Actor %1: %2").arg(a.id).arg(display(a.name)),ArtTarget::Actor,static_cast<int>(a.id));
                break;
            case ArtType::Picture:option("Picture Library",ArtTarget::Picture);break;
            case ArtType::Iconset:option("Picture Library + activate iconset",ArtTarget::Iconset);option("Picture Library only",ArtTarget::Picture);break;
            case ArtType::Windowskin:option("Picture Library + activate windowskin",ArtTarget::Windowskin);option("Picture Library only",ArtTarget::Picture);break;
            case ArtType::Enemy:option("New enemy (static graphic)",ArtTarget::Enemy);break;
            case ArtType::Animation:option("New database animation",ArtTarget::Animation);break;
            }
            add->setEnabled(!targets.empty());updatePresets();
        }catch(const std::exception& e){selectedBytes.clear();preview->setText("Preview unavailable");info->setText(display(e.what()));}
    };
    const auto rebuild=[&]{
        const auto* lib=currentLibrary();list->clear();const auto query=search->text().trimmed();
        if(lib)for(std::size_t i=0;i<lib->assets.size();++i){
            const auto& a=lib->assets[i];const auto path=display(a.path);
            if(typeSelect->currentData().toInt()!=-1&&typeSelect->currentData().toInt()!=static_cast<int>(a.type))continue;
            if(!path.contains(query,Qt::CaseInsensitive))continue;
            auto* item=new QListWidgetItem(typeName(a.type)+(a.type==ArtType::Tileset?" "+display(a.slot):QString{})+" | "+path,list);item->setData(Qt::UserRole,static_cast<int>(i));
        }
        if(list->count())list->setCurrentRow(0);else updateSelection();
    };
    const auto loadFolder=[&](const QString& path){
        try {
            auto next=discoverArtLibraries(native(path));
            list->clear();librarySelect->blockSignals(true);librarySelect->clear();libraries=std::move(next);
            for(const auto& lib:libraries)librarySelect->addItem(display(lib.credit.name)+QString(" (%1)").arg(static_cast<int>(lib.assets.size())));
            librarySelect->blockSignals(false);folderLabel->setText(path);
            settings.setValue("artLibraryFolder",path);rebuild();
        }catch(const std::exception& e){QMessageBox::warning(&dialog,"Art Libraries",display(e.what()));}
    };
    QObject::connect(choose,&QPushButton::clicked,&dialog,[&]{
        const auto path=QFileDialog::getExistingDirectory(&dialog,"Choose extracted library or collection",settings.value("artLibraryFolder").toString());
        if(!path.isEmpty())loadFolder(path);
    });
    QObject::connect(librarySelect,&QComboBox::currentIndexChanged,&dialog,[&](int){rebuild();});
    QObject::connect(typeSelect,&QComboBox::currentIndexChanged,&dialog,[&](int){rebuild();});
    QObject::connect(search,&QLineEdit::textChanged,&dialog,[&](const QString&){rebuild();});
    QObject::connect(list,&QListWidget::currentRowChanged,&dialog,[&](int){updateSelection();});
    QObject::connect(license,&QPushButton::clicked,&dialog,[&]{if(const auto* lib=currentLibrary())showCredits(&dialog,{lib->credit});});
    QObject::connect(projectCredits,&QPushButton::clicked,&dialog,[&]{showCredits(&dialog,staged.artCredits);});
    QObject::connect(destination,&QComboBox::currentIndexChanged,&dialog,[&](int){updatePresets();});
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{
        const auto* lib=currentLibrary();const auto* asset=currentAsset();const int idx=destination->currentIndex();
        if(!lib||!asset||idx<0||static_cast<std::size_t>(idx)>=targets.size()||selectedBytes.empty())return;
        const auto [target,id]=targets[idx];bool occupied=false;
        if(target==ArtTarget::Tileset)occupied=!tilesetSheets(staged,profile)[id].empty();
        if(target==ArtTarget::Player)occupied=!staged.characterPng.empty();
        if(target==ArtTarget::Actor)if(const auto* actor=findActor(staged.database,static_cast<RecordId>(id)))occupied=!actor->characterPng.empty();
        if(occupied&&QMessageBox::question(&dialog,"Replace existing asset","Replace the selected graphic? For tilesets this changes existing map tiles using that slot.",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        const bool usePresets=presets->isVisible()&&presets->isChecked();
        if(usePresets) {
            bool hasExisting=false;
            for(const auto& p:asset->collisionPresets)
                if(tilesetProperties(staged,profile).flags(artPresetTileId(*asset,id,p.index)))hasExisting=true;
            if(hasExisting&&QMessageBox::question(&dialog,"Apply collision presets",
                "Replace the passage and navigation settings of the listed tiles? Other attributes and tags will be preserved.",
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        }
        try {
            auto next=staged;const auto imported=importArtAsset(next,*lib,*asset,selectedBytes,target,id,occupied,profile,usePresets);
            // Check full serialized project budget and all gameplay references before committing the staged change.
            encodeProject(next);staged=std::move(next);changed=true;
            buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
            hint->setText(QString("Imported %1 (destination %2)%3. Click Apply imports to keep changes.").arg(display(asset->path)).arg(imported).arg(usePresets?" with collision presets":""));
            updatePresets();
        }catch(const std::exception& e){QMessageBox::warning(&dialog,"Import failed",display(e.what()));}
    });
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    return dialog.exec()==QDialog::Accepted&&changed;
}
}
