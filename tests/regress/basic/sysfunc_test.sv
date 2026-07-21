/// 系统函数测试: $time, $monitor
module sysfunc_test;
    reg [7:0] a;

    initial begin
        a = 8'h42;
        $display("t=%0d a=%h", $time, a);

        #5;
        a = 8'hAB;
        $display("t=%0d a=%h", $time, a);

        #5;
        $display("t=%0d a=%h", $time, a);

        $finish;
    end

    initial begin
        $monitor("[MON] t=%0d a=%h", $time, a);
    end
endmodule
