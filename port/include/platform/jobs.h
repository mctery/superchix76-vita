#ifndef PLATFORM_JOBS_H_
#define PLATFORM_JOBS_H_

namespace pf { namespace jobs
{

typedef void (*Batch)(void* context, int begin, int end, int thread);

struct Stats
{
    int batches;
    bool forked;
};

int threads();

Stats run(int count, int batchSize, Batch batch, void* context);

typedef void (*Task)(void* context);

void post(Task task, void* context);

}}

#endif
