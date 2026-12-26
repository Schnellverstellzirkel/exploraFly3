# Retain the game's recording loop and add tail and paired measurements.
s/p95 %.4f ms/p95 %.4f ms · p99 %.4f ms/
s/\* 95 \/ 100\]);/* 95 \/ 100], times[(times.size()-1)*99\/100]);/
/report("cast", shadow);/i\
    auto total = shadow;\
    if (total.size() != colour.size()) throw std::runtime_error("Mismatched timestamps");\
    for (size_t i = 0; i < total.size(); ++i) total[i] += colour[i];\
    report("cast+draw", total);
