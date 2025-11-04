(defproject demo-jepsen "0.1.0"
  :description "Jepsen tests for demo RocksDB app"
  :source-paths ["src"]
  :dependencies [[org.clojure/clojure "1.11.1"]
                 [jepsen "0.2.1"]]
  :main jepsen.demo-test
  :aot [jepsen.demo-test])

