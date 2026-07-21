/// repeat loop 测试 (display only, 避免 comb loop)
module repeat_test;
    initial begin
        repeat (3) begin
            $display("hello from repeat");
        end
        $finish;
    end
endmodule
