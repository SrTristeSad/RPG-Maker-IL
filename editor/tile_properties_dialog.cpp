#include "tile_properties_dialog.hpp"
#include "map_edit.hpp"
#include <QDialog>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>
#include <QListWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGroupBox>
#include <QVariant>
#include <array>
#include <utility>

bool editTileProperties(QWidget* parent,const std::vector<TileChoice>& choices,il::TileId initial,il::TileProperties& properties) {
    if(choices.empty()) return false;
    auto staged=properties;
    QDialog dialog(parent);
    dialog.setWindowTitle("Tileset Properties");
    dialog.resize(700,620);
    auto* root=new QVBoxLayout(&dialog);
    auto* content=new QHBoxLayout;
    root->addLayout(content,1);
    auto* list=new QListWidget;
    list->setIconSize(QSize(36,36));
    int selected=0;
    for(const auto& choice:choices) {
        auto* item=new QListWidgetItem(choice.icon,choice.label,list);
        item->setData(Qt::UserRole,static_cast<quint32>(choice.id));
        if(choice.id==initial) selected=list->count()-1;
    }
    content->addWidget(list,1);
    auto* panel=new QVBoxLayout;
    content->addLayout(panel,1);
    auto* preview=new QLabel;
    preview->setAlignment(Qt::AlignCenter);
    panel->addWidget(preview);
    auto* passage=new QGroupBox("Passage (4 directions)");
    auto* passageLayout=new QVBoxLayout(passage);
    const std::array<const char*,4> labels{"Allow down","Allow left","Allow right","Allow up"};
    const std::array<il::TileFlags,4> bits{il::blockDown,il::blockLeft,il::blockRight,il::blockUp};
    std::array<QCheckBox*,4> directions{};
    for(std::size_t i=0;i<directions.size();++i) {
        directions[i]=new QCheckBox(labels[i]);
        passageLayout->addWidget(directions[i]);
    }
    auto* row=new QHBoxLayout;
    auto* allow=new QPushButton("Allow all");
    auto* block=new QPushButton("Block all");
    row->addWidget(allow);row->addWidget(block);passageLayout->addLayout(row);
    auto* star=new QCheckBox("Star - above character");
    passageLayout->addWidget(star);
    panel->addWidget(passage);
    const std::array<const char*,4> attributes{"Ladder","Bush","Counter","Damage floor"};
    const std::array<il::TileFlags,4> attributeBits{il::ladderFlag,il::bushFlag,il::counterFlag,il::damageFlag};
    std::array<QCheckBox*,4> checks{};
    auto* terrainGroup=new QGroupBox("Terrain attributes");
    auto* terrainLayout=new QVBoxLayout(terrainGroup);
    for(std::size_t i=0;i<checks.size();++i) {
        checks[i]=new QCheckBox(attributes[i]);
        terrainLayout->addWidget(checks[i]);
    }
    auto* terrainRow=new QHBoxLayout;
    terrainRow->addWidget(new QLabel("Terrain tag"));
    auto* tag=new QSpinBox;
    tag->setRange(0,7);terrainRow->addWidget(tag);
    terrainLayout->addLayout(terrainRow);
    auto* navigation=new QComboBox;
    navigation->addItems({"Legacy (tags 1/2)","Dry land","Shallow water (boat + ship)","Deep water (ship)",
                          "Waterfall / no passage","Land - no airship landing"});
    terrainLayout->addWidget(new QLabel("Navigation surface"));terrainLayout->addWidget(navigation);
    auto* navHint=new QLabel("Explicit water blocks walking. Star tiles do not affect navigation.");
    navHint->setWordWrap(true);terrainLayout->addWidget(navHint);
    panel->addWidget(terrainGroup);
    panel->addStretch();
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    root->addWidget(buttons);
    bool loading=false;
    const auto updateEnabled=[&] {
        const auto active=!star->isChecked()&&!il::waterSurface(static_cast<il::Navigation>(navigation->currentIndex()));
        for(auto* box:directions) box->setEnabled(active);
        allow->setEnabled(active);block->setEnabled(active);navigation->setEnabled(!star->isChecked());
    };
    const auto store=[&] {
        if(loading || !list->currentItem()) return;
        const auto id=list->currentItem()->data(Qt::UserRole).toUInt();
        il::TileFlags flags=static_cast<il::TileFlags>((tag->value()<<12)|il::navigationFlags(static_cast<il::Navigation>(navigation->currentIndex())));
        for(std::size_t i=0;i<directions.size();++i) if(!directions[i]->isChecked()) flags|=bits[i];
        if(star->isChecked()) flags|=il::aboveCharacter;
        for(std::size_t i=0;i<checks.size();++i) if(checks[i]->isChecked()) flags|=attributeBits[i];
        staged.set(id,flags);
        updateEnabled();
    };
    const auto load=[&](QListWidgetItem* item) {
        if(!item) return;
        loading=true;
        const auto id=item->data(Qt::UserRole).toUInt();
        const auto flags=staged.flags(id);
        preview->setPixmap(item->icon().pixmap(72,72));
        for(std::size_t i=0;i<directions.size();++i) directions[i]->setChecked(!(flags&bits[i]));
        star->setEnabled(!il::isGroundTile(id));
        star->setChecked((flags&il::aboveCharacter)!=0);
        for(std::size_t i=0;i<checks.size();++i) checks[i]->setChecked((flags&attributeBits[i])!=0);
        tag->setValue((flags&il::terrainMask)>>12);
        navigation->setCurrentIndex(static_cast<int>(il::navigationType(flags)));
        updateEnabled();
        loading=false;
    };
    for(auto* box:directions) QObject::connect(box,&QCheckBox::toggled,&dialog,[&]{store();});
    for(auto* box:checks) QObject::connect(box,&QCheckBox::toggled,&dialog,[&]{store();});
    QObject::connect(star,&QCheckBox::toggled,&dialog,[&]{store();});
    QObject::connect(navigation,&QComboBox::currentIndexChanged,&dialog,[&](int){store();});
    QObject::connect(tag,&QSpinBox::valueChanged,&dialog,[&](int){store();});
    QObject::connect(allow,&QPushButton::clicked,&dialog,[&]{for(auto* box:directions) box->setChecked(true);});
    QObject::connect(block,&QPushButton::clicked,&dialog,[&]{for(auto* box:directions) box->setChecked(false);});
    QObject::connect(list,&QListWidget::currentItemChanged,&dialog,[&](QListWidgetItem* item,QListWidgetItem*){load(item);});
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    list->setCurrentRow(selected);
    if(dialog.exec()!=QDialog::Accepted || staged.entries()==properties.entries()) return false;
    properties=std::move(staged);
    return true;
}

