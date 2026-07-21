/// 惯性延迟测试: assign #2 y = a
/// y 应在 a 变化后 #2 时间单位更新 (immediate at init)
module inertial_delay;
    reg [7:0] a;
    wire [7:0] y;

    assign #2 y = a;

    initial begin
        a = 8'h42;             // t=0: initial value
        #1;
        a = 8'hAB;             // t=1: a changes, y schedules at t=3
        #4;                    // t=5: y should be 0xAB by now
        // y = 0xAB at t=3
        a = 8'h00;
        #1;                    // t=6
        $finish;
    end
endmodule
