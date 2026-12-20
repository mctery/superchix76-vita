#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#include <vector>
namespace x86 { typedef uint32_t reg32; }
struct Block { x86::reg32 size; int sizeClass; };
class BlockTable
{
public:
    BlockTable() : m_places(size_t(1) << m_bits) {}

    Block* find(x86::reg32 address)
    {
        for (size_t i = first(address); m_places[i].address; i = next(i))
            if (m_places[i].address == address)
                return &m_places[i].block;
        return nullptr;
    }
    void insert(x86::reg32 address, const Block& block)
    {
        if (Block* known = find(address))
        {
            *known = block;
            return;
        }
        if (++m_count * 2 > m_places.size())
            grow();
        put(Place{ address, block });
    }
    void erase(x86::reg32 address)
    {
        size_t hole = first(address);
        while (m_places[hole].address != address)
        {
            if (!m_places[hole].address)
                return;
            hole = next(hole);
        }
        // Those behind it move up, unless they are before their own first place then.
        for (size_t i = next(hole); m_places[i].address; i = next(i))
        {
            const size_t wanted = first(m_places[i].address), mask = m_places.size() - 1;
            if (((i - wanted) & mask) >= ((i - hole) & mask))
            {
                m_places[hole] = m_places[i];
                hole = i;
            }
        }
        m_places[hole].address = 0;
        --m_count;
    }

private:
    struct Place { x86::reg32 address; Block block; };

    size_t first(x86::reg32 address) const  { return (address >> 4) * 2654435769u >> (32 - m_bits); }
    size_t next(size_t i) const             { return (i + 1) & (m_places.size() - 1); }
    void put(const Place& place)
    {
        size_t i = first(place.address);
        while (m_places[i].address)
            i = next(i);
        m_places[i] = place;
    }
    void grow()
    {
        std::vector<Place> old(size_t(2) << m_bits);
        old.swap(m_places);
        ++m_bits;
        for (const Place& place : old)
            if (place.address)
                put(place);
    }

    unsigned            m_bits = 14;
    size_t              m_count = 0;
    std::vector<Place>  m_places;
};


int main()
{
    BlockTable table; std::unordered_map<uint32_t, uint32_t> model; std::vector<uint32_t> live; long finds = 0;
    for (long n = 0; n < 6000000; ++n)
    {
        const bool grow = (n / 300000) % 2 == 0; const uint32_t range = n < 3000000 ? 200000 : 12800000;
        uint32_t a = (uint32_t(rand()) % range + 1) * 16;
        if (rand() % 100 < (grow ? 60 : 35)) { if (!model.count(a)) live.push_back(a); model[a] = uint32_t(n); table.insert(a, Block{ uint32_t(n), int(n & 255) }); }
        else if (!live.empty()) { const size_t k = size_t(rand()) % live.size(); a = live[k]; live[k] = live.back(); live.pop_back(); model.erase(a); table.erase(a); }
        const uint32_t b = rand() % 2 && !live.empty() ? live[size_t(rand()) % live.size()] : (uint32_t(rand()) % range + 1) * 16;
        const auto m = model.find(b); const Block* t = table.find(b); ++finds;
        if ((m == model.end()) != (t == nullptr) || (t && (t->size != m->second || t->sizeClass != int(m->second & 255)))) { printf("wrong at %ld\n", n); return 1; }
    }
    for (const auto& m : model) if (!table.find(m.first) || table.find(m.first)->size != m.second) { printf("lost\n"); return 1; }
    printf("%ld looks right, %zu blocks at the end\n", finds, model.size());
}
