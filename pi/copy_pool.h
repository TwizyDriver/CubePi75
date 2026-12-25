// Kleine Thread-Gruppe fuer das Kopieren des Bildes in den Panel-Puffer. run(fn) ruft fn(x_lo, x_hi) fuer disjunkte Spaltenbereiche der Leinwand
// gleichzeitig auf (Bereich 0 im aufrufenden Thread) und kehrt zurueck, wenn alle fertig sind. Mit parts == 1 gibt es keine Threads.
#pragma once
#include <pthread.h>
#include <sched.h>

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "pi_map.h"

class CopyPool {
 public:
  CopyPool(int canvas_w, int parts, bool pin_away_from_core3) {
    n_ = pimap::column_ranges(canvas_w, parts, lo_, hi_);
    for (int i = 1; i < n_; i++) workers_.emplace_back([this, i, pin_away_from_core3] {
      if (pin_away_from_core3) {  // Kern 3 gehoert dem Refresh-Thread der Matrix-Bibliothek (SCHED_FIFO 99)
        cpu_set_t set;
        CPU_ZERO(&set);
        for (int c = 0; c < 3; c++) CPU_SET(c, &set);
        pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
      }
      loop(i);
    });
  }
  ~CopyPool() {
    {
      std::lock_guard<std::mutex> l(m_);
      stop_ = true;
    }
    cv_start_.notify_all();
    for (auto &t : workers_) t.join();
  }
  CopyPool(const CopyPool &) = delete;
  CopyPool &operator=(const CopyPool &) = delete;

  int parts() const { return n_; }

  void run(const std::function<void(int, int)> &fn) {
    if (n_ == 1) { fn(lo_[0], hi_[0]); return; }
    {
      std::lock_guard<std::mutex> l(m_);
      job_ = &fn;
      pending_ = n_ - 1;
      gen_++;
    }
    cv_start_.notify_all();
    fn(lo_[0], hi_[0]);
    std::unique_lock<std::mutex> l(m_);
    cv_done_.wait(l, [&] { return pending_ == 0; });
    job_ = nullptr;
  }

 private:
  void loop(int i) {
    unsigned seen = 0;
    for (;;) {
      const std::function<void(int, int)> *job;
      {
        std::unique_lock<std::mutex> l(m_);
        cv_start_.wait(l, [&] { return stop_ || gen_ != seen; });
        if (stop_) return;
        seen = gen_;
        job = job_;
      }
      (*job)(lo_[i], hi_[i]);
      {
        std::lock_guard<std::mutex> l(m_);
        if (--pending_ == 0) cv_done_.notify_one();
      }
    }
  }

  int n_ = 1, lo_[8] = {}, hi_[8] = {};
  std::vector<std::thread> workers_;
  std::mutex m_;
  std::condition_variable cv_start_, cv_done_;
  const std::function<void(int, int)> *job_ = nullptr;
  int pending_ = 0;
  unsigned gen_ = 0;
  bool stop_ = false;
};
