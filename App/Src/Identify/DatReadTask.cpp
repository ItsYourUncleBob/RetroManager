#include "Identify/DatReadTask.h"

#include "Identify/DatFileReader.h"
#include "Identify/DatHitSink.h"

namespace RetroManager
{

void DatReadTask::Run()
{
    DatHitSink sink(*m_wanted, m_file.group, m_fileIndex);
    m_result = DatFileReader::Read(m_file.path, sink, m_cancel.get());
    if (IsCancelled())
        return;
    m_hits = sink.TakeHits(m_file.path.stem().string());
}

} // namespace RetroManager
