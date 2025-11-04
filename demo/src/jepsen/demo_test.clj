(ns jepsen.demo-test
  (:require [clojure.test :refer :all]
            [jepsen [checker :as checker]
                    [independent :as independent]]
            [knossos.model :as kmodel]
            [clojure.string :as str]
            [clojure.java.io :as io]
            [clojure.pprint :refer [pprint]]))

;; Configuration
(def tmp-dir "/home/nash/cj/jepsen/jepsen/tmp")
(def base-dir (str tmp-dir "/demo"))
(def cmd-dir (str base-dir "/cmd"))
(def resp-dir (str base-dir "/response"))

(defn ensure-dirs []
  "Create necessary directories"
  (doseq [dir [cmd-dir resp-dir]]
    (.mkdirs (io/file dir))))

(defn start-demo-processes []
  "Start demo-server and demo-client processes"
  (println "Starting demo processes...")
  (let [runtime (Runtime/getRuntime)
        server-cmd (into-array String ["/bin/bash" "-c" 
          "cd /home/nash/cj/jepsen/jepsen/demo && ./demo-server > /tmp/server.log 2>&1"])
        client-cmd (into-array String ["/bin/bash" "-c"
          (str "export DEMO_CMD_DIR=" cmd-dir " && "
               "export DEMO_RESP_DIR=" resp-dir " && "
               "export DEMO_SERVER_HOST=127.0.0.1 && "
               "export DEMO_SERVER_PORT=9999 && "
               "cd /home/nash/cj/jepsen/jepsen/demo && ./demo-client > /tmp/client.log 2>&1")])]
    (.exec runtime server-cmd)
    (Thread/sleep 1500)
    (.exec runtime client-cmd)
    (Thread/sleep 1000)
    (println "Demo processes started")))

(defn stop-demo-processes []
  "Stop demo-server and demo-client processes"
  (println "Stopping demo processes...")
  (let [runtime (Runtime/getRuntime)
        cmd (into-array String ["/bin/bash" "-c" 
          "killall -9 demo-server demo-client 2>/dev/null || true"])]
    (.exec runtime cmd)
    (Thread/sleep 500)
    (println "Demo processes stopped")))

(def counter (atom 0))

(defn send-command [cmd]
  "Send a command and wait for response"
  (let [seqno (swap! counter inc)
        cmd-file (str cmd-dir "/cmd-" seqno ".txt")
        resp-file (str resp-dir "/cmd-" seqno ".txt")]
    (spit cmd-file cmd)
    (let [start (System/currentTimeMillis)]
      (loop []
        (if (.exists (io/file resp-file))
          (str/trim (slurp resp-file))
          (if (< (- (System/currentTimeMillis) start) 3000)
            (do (Thread/sleep 50) (recur))
            "TIMEOUT"))))))

(defn invoke-op [op]
  "Execute an operation and return the result with timing"
  (let [invoke-time (System/nanoTime)
        result (case (:f op)
                 :write
                 (let [key (str (:key op))
                       value (str (:value op))
                       response (send-command (str "write " key " " value))]
                   (if (= response "OK")
                     (assoc op :type :ok :value (:value op))
                     (assoc op :type :fail :error response)))
                 
                 :read
                 (let [key (str (:key op))
                       response (send-command (str "read " key))]
                   (if (str/starts-with? response "OK")
                     (let [parts (str/split response #" ")]
                       (if (> (count parts) 1)
                         (assoc op :type :ok :value (try (Long/parseLong (parts 1))
                                                          (catch Exception _ (parts 1))))
                         (assoc op :type :ok :value nil)))
                     (assoc op :type :ok :value nil)))
                 
                 (assoc op :type :fail :error "unknown operation"))
        complete-time (System/nanoTime)]
    [; Invoke event
     (assoc op
            :type :invoke
            :time invoke-time)
     ; Completion event
     (assoc result
            :time complete-time)]))

(defn generate-history []
  "Generate a test history with concurrent read/write operations"
  (let [history (atom [])
        index (atom 0)]
    ; Create operations with different processes to allow true concurrency
    ; Process ID will be based on thread, allowing multiple concurrent operations
    (let [operations (for [client-id (range 5)  ; 5 concurrent threads
                           key-id (range 3)     ; 3 keys
                           op-id (range 4)]     ; 4 ops per key
                       {:process client-id
                        :f (if (= (mod op-id 2) 0) :write :read)
                        :key key-id
                        :value (if (= (mod op-id 2) 0) (inc op-id) nil)})
          
          ; Create threads that execute operations sequentially but concurrently from other threads
          threads (mapv (fn [process-id operations-for-process]
                         (Thread.
                          (fn []
                            (doseq [op operations-for-process]
                              (try
                                (let [[invoke-event completion-event] (invoke-op op)]
                                  (swap! history conj invoke-event)
                                  (Thread/sleep 5)  ; Small delay between invoke and completion
                                  (swap! history conj completion-event))
                                (catch Exception e
                                  (println "Error executing op:" (.getMessage e))))
                              (Thread/sleep 30)))))  ; Delay between operations
                       
                       (range 5)
                       (partition-by :process (sort-by :process operations)))]
      (doseq [t threads]
        (.start t))
      (doseq [t threads]
        (.join t))
      @history)))

(defn run-linearizability-test []
  "Run the linearizability test"
  (println "\n=== Jepsen Linearizability Test for Demo DB ===\n")
  
  (ensure-dirs)
  (start-demo-processes)
  
  (try
    (println "Generating test history with concurrent operations...")
    (let [history (generate-history)
          _ (println (str "Generated " (count history) " events"))
          
          ; Separate into operations and group by type
          write-ops (filter #(= (:f %) :write) history)
          read-ops (filter #(= (:f %) :read) history)
          ok-ops (filter #(= (:type %) :ok) history)
          fail-ops (filter #(= (:type %) :fail) history)
          
          ; Group by key
          history-by-key (group-by :key history)
          
          ; Run linearizability checker
          checker (checker/linearizable {:model (kmodel/cas-register)})
          check-result (checker/check checker {:name "demo-test"} history {})
          
          valid (:valid? check-result)]
      
      (println "\n" (apply str (repeat 60 "=")))
      (println "TEST RESULTS SUMMARY")
      (println (apply str (repeat 60 "=")))
      
      ; Overall Status
      (println "\n📊 Overall Status:")
      (println (str "  Linearizability: " (if valid "✓ PASS" "✗ FAIL")))
      (println (str "  Total Events: " (count history)))
      (println (str "  Total Operations: " (/ (count history) 2)))
      
      ; Operation Statistics
      (println "\n📈 Operation Statistics:")
      (println (str "  Write Operations: " (count (filter #(= (:f %) :write) (filter #(= (:type %) :invoke) history)))))
      (println (str "  Read Operations: " (count (filter #(= (:f %) :read) (filter #(= (:type %) :invoke) history)))))
      (println (str "  Successful: " (count (filter #(= (:type %) :ok) history))))
      (println (str "  Failed: " (count fail-ops)))
      
      ; Success Rate
      (let [total-completions (+ (count ok-ops) (count fail-ops))
            success-rate (if (> total-completions 0)
                           (double (/ (count ok-ops) total-completions))
                           0)]
        (println (str "  Success Rate: " (format "%.1f%%" (* success-rate 100)))))
      
      ; Key Statistics
      (println "\n🔑 Key Statistics:")
      (doseq [[key ops] (sort (seq history-by-key))]
        (let [ops-on-key (filter #(= (:f %) :invoke) ops)
              writes (count (filter #(= (:f %) :write) ops-on-key))
              reads (count (filter #(= (:f %) :read) ops-on-key))]
          (println (str "  Key " key ": " writes " writes, " reads " reads"))))
      
      ; Detailed Operation Sample
      (println "\n📋 Sample Operations (first 15 events):")
      (doseq [i (range (min 15 (count history)))]
        (let [op (nth history i)
              type-str (str (:type op))
              f-str (str (:f op))
              key-str (str (:key op))
              val-str (if (:value op) (str (:value op)) "nil")
              time-str (str (:time op))]
          (println (format "  %2d. %s [%s] %s(key:%s) => %s" 
                          (inc i) type-str f-str f-str key-str val-str))))
      
      ; Timing Analysis
      (let [invoke-events (filter #(= (:type %) :invoke) history)
            complete-events (filter #(= (:type %) :ok) history)]
        (when (and (seq invoke-events) (seq complete-events))
          (let [times (map :time invoke-events)
                durations (map :time complete-events)
                min-time (apply min times)
                max-time (apply max times)]
            (println "\n⏱️  Timing Analysis:")
            (println (str "  First event: " min-time))
            (println (str "  Last event: " (apply max durations)))
            (println (str "  Test duration: " (format "%.2f ms" (/ (- max-time min-time) 1000000.0)))))))
      
      ; Checker Results
      (println "\n🔍 Linearizability Checker:")
      (if valid
        (println "  ✅ All operations can be reordered into a valid sequential execution")
        (do
          (println "  ❌ Operations violate linearizability!")
          (when (:error check-result)
            (println "  Error details:")
            (pprint (:error check-result)))))
      
      (println "\n" (apply str (repeat 60 "=")))
      (println "CONCLUSION")
      (println (apply str (repeat 60 "=")))
      (if valid
        (println "\n✅ SUCCESS: Demo RocksDB system maintains linearizability!")
        (println "\n❌ FAILURE: Linearizability violations detected!")))
    
    (finally
      (stop-demo-processes))))

(defn -main
  "Run the Jepsen linearizability test"
  [& args]
  (run-linearizability-test))
