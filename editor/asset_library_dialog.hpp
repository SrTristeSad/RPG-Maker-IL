#pragma once
class QWidget;
namespace il {
struct ProjectDocument;
// Returns true only when the user confirms the staged imports.
bool editArtLibraries(QWidget* parent,ProjectDocument& staged);
}
