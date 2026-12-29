// ProjectDoc.h: the documentation page and the description of an object's PixInsight project, built from the
// object's state (ProjectState.h) whenever the panel saves the project. The page goes to
// {state}/work/<OBJECT>/doc/index.html, with the stages' previews copied into doc/img/; PixInsight embeds the folder
// in the project (project save --documentation), and shows it with File > Project Documentation.
//
// Portable C++ with no PCL, so it is tested without PixInsight (make jobs-test).

#ifndef __ProjectDoc_h
#define __ProjectDoc_h

#include "MiniJSON.h"

#include <string>
#include <vector>

namespace astroagent
{

// Several lines, laid out for PixInsight's monospaced Description field, separated by U+2028 LINE SEPARATOR
// (LINE_SEPARATOR): PixInsight's console ends a command at a line break, and Qt shows U+2028 as one. The object, its
// type and constellation, then EQUIPMENT (telescope, camera, data source), ACQUISITION (integration, per filter) and
// PROCESSING (calibration, stacking, palette, look, stages) with their labels in a column. Never a site's coordinates.
std::string ProjectDescription( const mjson::Value& state );
// The same parts on one line, joined by " \xC2\xB7 ", when line breaks cannot be passed.
std::string ProjectDescriptionLine( const mjson::Value& state );
extern const char* const LINE_SEPARATOR;

// A duration as people say it ("5 h 12 min"), and the processing time on one line: the work recorded in the state
// (processing.active_s, .turns) and the days, from the state's creation to its last stage done.
std::string WorkDuration( double seconds );
std::string WorkTime( const mjson::Value& state );

// The Nebulis processing report (nebulis-processing-report, version 1) for nebulis/report.json in the archive:
// the summary (the project description), the stages (decisions as measurements, the note, the first preview the
// archive holds), the final files and the conversation as its log. archived: the archive's entry names.
std::string NebulisReport( const mjson::Value& state, const std::vector<std::string>& archived,
                           const std::string& toolVersion, const std::string& now = std::string() );   // toolVersion: PixInsight's

// The page, from the state (previews: the file names under img/ for each stage, as BuildProjectDoc copied them).
std::string ProjectDocHTML( const mjson::Value& state, const std::string& author, const std::string& now );

struct ProjectDoc
{
   std::string error;         // empty: built
   std::string dir;           // the documentation folder (holds index.html)
   std::string description;       // ProjectDescription()
   std::string descriptionLine;   // ProjectDescriptionLine()
};

// Reads the object's state and writes its documentation folder. Previews are copied only from inside
// workspaceRoot (JPEG or PNG files). now: an ISO 8601 UTC time, for the tests (empty: the clock).
ProjectDoc BuildProjectDoc( const std::string& stateRoot, const std::string& workspaceRoot, const std::string& object,
                            const std::string& author, const std::string& now = std::string() );

// The local export (export_local, Settings: Export folder): AstroBin's form fields and an r/astrophotography post,
// from the state, with the texts the agent gives (in the object's publish_language). Never a site's coordinates.
struct LocalExportText
{
   std::string title, description;   // description: AstroBin's description, the post's own words (empty: a placeholder)
   std::string imageFile;            // the image to upload (<NAME>.jpg)
   std::string subjectType;          // AstroBin's subject type, empty: DEEP_SKY
   std::string dataSource;           // AstroBin's data source, empty: BACKYARD, or AMATEUR_HOSTING with a provider
};
std::string AstrobinJSON( const mjson::Value& state, const LocalExportText& text, const std::string& pixinsightVersion );
std::string RedditPost( const mjson::Value& state, const LocalExportText& text, const std::string& pixinsightVersion );

// The processing notes of a published picture (nebulis_publish's notes, nebulis_set_notes, processing_notes): how it
// was processed, in English, one step a line in the processing order ("Deconvolution: BlurXTerminator (stellar 0.5,
// non-stellar 0.5)"), from the stages' decisions and capture. Only what was applied: no candidate, gate, measurement,
// file, path, view or checkpoint, and never a site, a coordinate or the panel's name. viewId: the published view; its
// palette (LDN1630_HOO) chooses among several palettes of one session. At most 14 lines of at most 160 characters.
std::vector<std::string> ProcessingNoteLines( const mjson::Value& state, const std::string& viewId = std::string() );
std::string ProcessingNotes( const mjson::Value& state, const std::string& viewId = std::string() );   // joined by \n
// What a note to publish must not hold: a path or file name, an IP address, coordinates, the words astroagent, agent,
// AI or panel, one of names (the user's account name). Empty: none.
std::vector<std::string> NotesProblems( const std::string& text, const std::vector<std::string>& names = {} );
// nebulis_publish and nebulis_set_notes, before the user's approval: the notes the agent gave (history or notes) are
// checked and set as args.notes, or built from the object's state ({stateRoot}/work/<object>/state.json) when the
// object's publish_language is English. Returns why the call cannot be sent (empty: send it, with args.notes if any).
std::string PrepareNebulisNotes( const std::string& tool, mjson::Value& args, const std::string& stateRoot,
                                 const std::vector<std::string>& names = {} );
// processing_notes: the lines for {object, view_id?}, with the object's publish_language and what to do with them.
std::string ProcessingNotesText( const mjson::Value& args, const std::string& stateRoot, bool& isError );

} // namespace astroagent

#endif // __ProjectDoc_h
